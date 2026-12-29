// Trains and judges the forecast of M6 on simulated trips.
//   samples: writes what the AI model sees, and what it should answer, for model/train.py
//   choose: tries settings on the validation trips
//   compare: the straight line against the AI model, on the validation trips. With --final on the
//   test trips, which must not influence any choice.
//   With --fresh on 600 trips of another seed, for a more certain figure: the set is called train
//   there, but no model has seen them
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "cold_chain/model_predictor.hpp"
#include "forecast_score.hpp"
#include "sha256_host.hpp"

using namespace cold_chain;

namespace {

constexpr std::uint32_t kSeed = 1;
constexpr std::uint32_t kTrips = 1'000;

struct TripData {
    PracticePlan plan;
    std::vector<PracticeReading> readings;
};

std::vector<TripData> Trips(PracticeSet set, std::uint32_t seed = kSeed) {
    std::vector<TripData> trips;
    for (std::uint32_t number = 1; number <= kTrips; ++number) {
        if (SetOf(number) == set) {
            PracticePlan plan = MakePlan(seed, number);
            std::vector<PracticeReading> readings = RunTrip(plan, seed);
            trips.push_back({std::move(plan), std::move(readings)});
        }
    }
    return trips;
}

// Rows of 32-bit floats: the inputs, and then the change of the load at each moment ahead.
void WriteSamples(const std::filesystem::path& folder, PracticeSet set) {
    const std::filesystem::path path =
        folder / ("simulated-samples-" + std::string(NameOf(set)) + ".f32");
    std::ofstream file(path, std::ios::binary);
    std::uint32_t rows = 0;
    for (const TripData& trip : Trips(set)) {
        History history;
        std::uint32_t seconds = 0;
        for (std::size_t i = 0; i < trip.readings.size(); ++i) {
            seconds += 60;
            history.Add(seconds, trip.readings[i].load, trip.readings[i].air);
            std::array<float, kModelInputs + kForecastMinutes.size()> row{};
            ModelInputs inputs;
            float now = 0;
            if (i + 60 >= trip.readings.size() || !MakeModelInputs(history, inputs) ||
                !RecentLoad(history, now)) {
                continue;
            }
            std::copy(inputs.begin(), inputs.end(), row.begin());
            bool complete = true;
            for (std::size_t j = 0; j < kForecastMinutes.size(); ++j) {
                const SensorReading& later =
                    trip.readings[i + static_cast<std::size_t>(kForecastMinutes[j])].load;
                complete = complete && later.status == SensorStatus::kOk;
                row[kModelInputs + j] = static_cast<float>(later.centi_celsius) / 100.0F - now;
            }
            if (complete) {
                file.write(reinterpret_cast<const char*>(row.data()), sizeof(row));
                ++rows;
            }
        }
    }
    file.close();
    if (!file) {
        throw std::runtime_error("cannot write " + path.string());
    }
    std::cout << path.string() << ": " << rows << " rows\n";
}

SetScore ScoreSet(const std::vector<TripData>& trips,
                  const std::vector<std::vector<std::optional<Forecast>>>& forecasts,
                  std::int16_t margin) {
    ForecastWarner::Settings settings;
    settings.margin = margin;
    SetScore score;
    for (std::size_t i = 0; i < trips.size(); ++i) {
        score.Add(ScoreForecasts(trips[i].plan, trips[i].readings, forecasts[i], settings));
    }
    return score;
}

std::vector<std::vector<std::optional<Forecast>>> ForecastAll(const std::vector<TripData>& trips,
                                                             Predictor& predictor) {
    std::vector<std::vector<std::optional<Forecast>>> forecasts;
    forecasts.reserve(trips.size());
    for (const TripData& trip : trips) {
        forecasts.push_back(ForecastTrip(trip.readings, predictor));
    }
    return forecasts;
}

// The mean difference between forecast and reading, in °C, for each moment ahead.
std::array<double, kForecastMinutes.size()> MeanErrors(
    const std::vector<TripData>& trips,
    const std::vector<std::vector<std::optional<Forecast>>>& forecasts) {
    std::array<double, kForecastMinutes.size()> errors{};
    for (std::size_t j = 0; j < errors.size(); ++j) {
        const auto ahead = static_cast<std::size_t>(kForecastMinutes[j]);
        double sum = 0;
        double count = 0;
        for (std::size_t t = 0; t < trips.size(); ++t) {
            for (std::size_t i = 0; i + ahead < trips[t].readings.size(); ++i) {
                const SensorReading& later = trips[t].readings[i + ahead].load;
                if (forecasts[t][i] && later.status == SensorStatus::kOk) {
                    sum += std::abs((*forecasts[t][i])[j] - later.centi_celsius) / 100.0;
                    count += 1;
                }
            }
        }
        errors[j] = sum / count;
    }
    return errors;
}

void PrintScore(const SetScore& score) {
    std::printf("caught %3u of %3u (%5.1f%%)  false %3u, %.2f a day, in %2u trips  right %3u of %3u\n",
                score.caught, score.breaches, 100 * score.Caught(), score.false_warnings,
                score.FalsePerDay(), score.trips_with_false_warning, score.right,
                score.trips - score.too_early);
}

// Tries margins, and lengths of the straight line, on the trips that are meant for choosing.
void Choose() {
    const std::vector<TripData> trips = Trips(PracticeSet::kValidation);
    const auto try_margins = [&trips](const char* name, Predictor& predictor) {
        const auto forecasts = ForecastAll(trips, predictor);
        for (const int margin : {-20, -15, -10, -5, 0, 5, 10, 15, 20}) {
            std::printf("%-12s margin %3d  ", name, margin);
            PrintScore(ScoreSet(trips, forecasts, static_cast<std::int16_t>(margin)));
        }
    };
    for (const std::size_t minutes : {20U, 30U, 45U, 60U, 90U}) {
        TrendPredictor trend(minutes);
        try_margins(("line " + std::to_string(minutes) + " min").c_str(), trend);
    }
    ModelPredictor model(HostSha256);
    try_margins("model", model);
}

void Compare(const std::vector<PracticeSet>& sets, std::uint32_t seed = kSeed) {
    std::cout << "SIMULATED trips from a heat model, not measured on a real cool box.\n";
    TrendPredictor trend;
    ModelPredictor model(HostSha256);
    for (const PracticeSet set : sets) {
        const std::vector<TripData> trips = Trips(set, seed);
        for (Predictor* const method : {static_cast<Predictor*>(&trend), static_cast<Predictor*>(&model)}) {
            const auto forecasts = ForecastAll(trips, *method);
            std::printf("%-11s %-5s ", NameOf(set), method == &trend ? "line" : "model");
            PrintScore(ScoreSet(trips, forecasts, 0));
            std::printf("%17s mean error in °C:", "");
            const auto errors = MeanErrors(trips, forecasts);
            for (std::size_t j = 0; j < errors.size(); ++j) {
                std::printf("  %d min %.3f", kForecastMinutes[j], errors[j]);
            }
            std::printf("\n");
        }
    }
}

}  // namespace

int main(int count, char** values) {
    try {
        const std::vector<std::string> arguments(values + 1, values + count);
        if (arguments.size() == 2 && arguments[0] == "samples") {
            std::filesystem::create_directories(arguments[1]);
            WriteSamples(arguments[1], PracticeSet::kTrain);
            WriteSamples(arguments[1], PracticeSet::kValidation);
        } else if (arguments == std::vector<std::string>{"choose"}) {
            Choose();
        } else if (arguments == std::vector<std::string>{"compare"}) {
            Compare({PracticeSet::kValidation});
        } else if (arguments == std::vector<std::string>{"compare", "--final"}) {
            Compare({PracticeSet::kTest, PracticeSet::kOtherBoxes});
        } else if (arguments == std::vector<std::string>{"compare", "--fresh"}) {
            Compare({PracticeSet::kTrain}, kSeed + 1);
        } else {
            std::cerr << "cold_chain_forecast samples FOLDER | choose | compare [--final | --fresh]\n";
            return 2;
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
