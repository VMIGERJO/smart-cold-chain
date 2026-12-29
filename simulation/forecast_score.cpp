#include "forecast_score.hpp"

#include <stdexcept>

using namespace cold_chain;

TripScore ScoreTrip(const std::vector<Warning>& warnings, std::optional<std::uint32_t> breach,
                    Warning breached) {
    TripScore score;
    score.breach = breach;
    score.minutes = breach ? *breach - 1 : static_cast<std::uint32_t>(warnings.size());
    Warning before = Warning::kNone;
    std::uint32_t started = 0;
    for (std::uint32_t minute = 1; minute <= score.minutes; ++minute) {
        const Warning now = warnings[minute - 1];
        if (now != before && now != Warning::kNone) {
            started = minute;
            const bool in_time = breach && *breach - minute <= kFalseAfterMinutes;
            score.false_warnings += in_time && now == breached ? 0U : 1U;
        }
        before = now;
    }
    if (breach && before == breached && breached != Warning::kNone) {
        score.ahead = *breach - started;
        score.caught = score.ahead >= kLeadMinutes;
    }
    return score;
}

std::vector<std::optional<Forecast>> ForecastTrip(const std::vector<PracticeReading>& readings,
                                                  Predictor& predictor) {
    std::vector<std::optional<Forecast>> forecasts;
    forecasts.reserve(readings.size());
    History history;
    std::uint32_t seconds = 0;
    for (const PracticeReading& reading : readings) {
        seconds += 60;
        history.Add(seconds, reading.load, reading.air);
        Forecast forecast{};
        forecasts.push_back(predictor.Predict(history, forecast) ? std::optional(forecast)
                                                                 : std::nullopt);
    }
    return forecasts;
}

TripScore ScoreForecasts(const PracticePlan& plan, const std::vector<PracticeReading>& readings,
                         const std::vector<std::optional<Forecast>>& forecasts,
                         const ForecastWarner::Settings& settings) {
    Limits limits;
    if (!FindLimits(plan.profile, limits)) {
        throw std::invalid_argument("no such profile");
    }
    ForecastWarner warner(limits, settings);
    std::vector<Warning> warnings;
    warnings.reserve(forecasts.size());
    for (const std::optional<Forecast>& forecast : forecasts) {
        warnings.push_back(warner.Update(forecast ? &*forecast : nullptr));
    }
    const std::optional<std::uint32_t> breach = FirstBreach(readings);
    Warning breached = Warning::kNone;
    if (breach) {
        const bool cold = readings[*breach - 1].alarm == Alarm::kTooCold;
        breached = cold ? Warning::kColdSoon : Warning::kWarmSoon;
    }
    return ScoreTrip(warnings, breach, breached);
}

void SetScore::Add(const TripScore& trip) {
    ++trips;
    if (trip.TooEarly()) {
        ++too_early;
        return;
    }
    minutes += trip.minutes;
    breaches += trip.breach ? 1U : 0U;
    caught += trip.caught ? 1U : 0U;
    false_warnings += trip.false_warnings;
    trips_with_false_warning += trip.false_warnings > 0 ? 1U : 0U;
    right += trip.false_warnings == 0 && (trip.caught || !trip.breach) ? 1U : 0U;
}
