#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "cold_chain/forecast.hpp"
#include "practice_trip.hpp"

// How good the warnings of a prediction are on simulated trips (CC-07). The straight line and the
// AI model get exactly the same rules.

// CC-07: a breach has to be predicted this many minutes ahead.
inline constexpr std::uint32_t kLeadMinutes = 30;
// A forecast looks 60 minutes ahead. A warning is false if no limit is broken in twice that time.
inline constexpr std::uint32_t kFalseAfterMinutes = 120;

struct TripScore {
    std::optional<std::uint32_t> breach;
    // The warning for the right limit was on from 30 minutes before the breach until the breach.
    bool caught = false;
    // Minutes from the start of that last warning to the breach, or 0 without one.
    std::uint32_t ahead = 0;
    // Warnings before the breach that were not followed by it in time.
    std::uint32_t false_warnings = 0;
    // Minutes in which a false warning could start: until the breach, or the end of the trip.
    std::uint32_t minutes = 0;

    // A breach in the first 30 minutes cannot be predicted that far ahead.
    bool TooEarly() const { return breach && *breach <= kLeadMinutes; }
};

// `warnings` has one value for each minute, counted from 1. `breached` is what the breach was.
TripScore ScoreTrip(const std::vector<cold_chain::Warning>& warnings,
                    std::optional<std::uint32_t> breach, cold_chain::Warning breached);

// The forecast for every minute of a trip, as the device would make it.
std::vector<std::optional<cold_chain::Forecast>> ForecastTrip(
    const std::vector<PracticeReading>& readings, cold_chain::Predictor& predictor);

TripScore ScoreForecasts(const PracticePlan& plan, const std::vector<PracticeReading>& readings,
                         const std::vector<std::optional<cold_chain::Forecast>>& forecasts,
                         const cold_chain::ForecastWarner::Settings& settings);

struct SetScore {
    std::uint32_t trips = 0;
    std::uint32_t breaches = 0;  // without those in the first 30 minutes
    std::uint32_t too_early = 0;
    std::uint32_t caught = 0;
    std::uint32_t false_warnings = 0;
    std::uint32_t trips_with_false_warning = 0;
    std::uint32_t right = 0;  // trips without any mistake
    std::uint32_t minutes = 0;

    void Add(const TripScore& trip);
    double Caught() const { return breaches > 0 ? 1.0 * caught / breaches : 0; }
    double FalsePerDay() const { return minutes > 0 ? 1'440.0 * false_warnings / minutes : 0; }
};
