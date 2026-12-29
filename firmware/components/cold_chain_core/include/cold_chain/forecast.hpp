#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/alarm.hpp"
#include "cold_chain/history.hpp"

namespace cold_chain {

// How far ahead a forecast looks, in minutes.
inline constexpr std::array<int, 4> kForecastMinutes{15, 30, 45, 60};

// The expected load temperature at each of those moments, in hundredths of a degree Celsius.
using Forecast = std::array<std::int16_t, kForecastMinutes.size()>;

// Something that can look ahead. It may fail, and nothing that keeps the load safe waits for it.
class Predictor {
public:
    virtual ~Predictor() = default;

    // Returns false if it has no forecast.
    virtual bool Predict(const History& history, Forecast& out) = 0;
};

// The simple method that the AI model has to beat: the straight line that fits the last readings
// best, drawn on into the future.
class TrendPredictor : public Predictor {
public:
    // 45 minutes was best on the validation trips.
    explicit TrendPredictor(std::size_t minutes = 45) : minutes_(minutes) {}
    bool Predict(const History& history, Forecast& out) override;

private:
    std::size_t minutes_;
};

// What the AI model gets to see, in °C. The training program writes these same numbers, so the
// model meets the same calculation on the device as when it learned.
inline constexpr std::size_t kModelInputs = 18;
using ModelInputs = std::array<float, kModelInputs>;

// Returns false without a good load reading in the last minutes, or right after the start.
bool MakeModelInputs(const History& history, ModelInputs& out);

// The mean of the newest load readings. The model predicts the change from here, in °C.
// Returns false if they all failed.
bool RecentLoad(const History& history, float& celsius);

enum class Warning : std::uint8_t {
    kNone = 0,
    kColdSoon = 1,
    kWarmSoon = 2,
};

// Turns forecasts into a warning that a limit is coming (CC-07).
class ForecastWarner {
public:
    struct Settings {
        // How far outside the limits a forecast must be, in hundredths of a degree. Of the values
        // tried on the validation trips, 0 was best for the straight line and for the model.
        std::int16_t margin = 0;
        // This many forecasts in a row have to agree before the warning starts, or stops.
        int start_after = 3;
        int stop_after = 15;
    };

    ForecastWarner(const Limits& limits, const Settings& settings)
        : limits_(limits), settings_(settings) {}

    // Call once a minute, with null if there is no forecast. A short gap does not end a warning.
    Warning Update(const Forecast* forecast);
    Warning Current() const { return warning_; }

private:
    Limits limits_;
    Settings settings_;
    Warning warning_ = Warning::kNone;
    Warning candidate_ = Warning::kNone;
    int agreed_ = 0;
};

}  // namespace cold_chain
