// Trains and judges the forecast of M6 on simulated trips.
//   samples: writes what the AI model sees, and what it should answer, for model/train.py
//   compare: the straight line against the AI model
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "forecast_score.hpp"

using namespace cold_chain;

namespace {

constexpr std::uint32_t kSeed = 1;
constexpr std::uint32_t kTrips = 1'000;

struct TripData {
    PracticePlan plan;
    std::vector<PracticeReading> readings;
};

std::vector<TripData> Trips(PracticeSet set) {
    std::vector<TripData> trips;
    for (std::uint32_t number = 1; number <= kTrips; ++number) {
        if (SetOf(number) == set) {
            PracticePlan plan = MakePlan(kSeed, number);
            std::vector<PracticeReading> readings = RunTrip(plan, kSeed);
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

}  // namespace

int main(int count, char** values) {
    try {
        const std::vector<std::string> arguments(values + 1, values + count);
        if (arguments.size() == 2 && arguments[0] == "samples") {
            std::filesystem::create_directories(arguments[1]);
            WriteSamples(arguments[1], PracticeSet::kTrain);
            WriteSamples(arguments[1], PracticeSet::kValidation);
            return 0;
        }
        for (std::size_t minutes : {20U, 30U, 45U, 60U, 90U, 120U}) {
            TrendPredictor trend(minutes);
            std::vector<std::vector<std::optional<Forecast>>> all;
            const auto trips = Trips(PracticeSet::kValidation);
            for (const auto& t : trips) all.push_back(ForecastTrip(t.readings, trend));
            for (int margin : {-40, -20, 0, 20, 50, 80}) {
                SetScore s;
                for (std::size_t i = 0; i < trips.size(); ++i)
                    s.Add(ScoreForecasts(trips[i].plan, trips[i].readings, all[i],
                                         {static_cast<std::int16_t>(margin), 3, 15}));
                std::printf("%3zu %4d caught %5.1f%% false/day %.2f trips-false %u right %u/%u\n",
                            minutes, margin, 100 * s.Caught(), s.FalsePerDay(),
                            s.trips_with_false_warning, s.right, s.trips - s.too_early);
            }
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
