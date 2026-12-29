#include "cold_chain/forecast.hpp"

#include <algorithm>
#include <cmath>

namespace cold_chain {
namespace {

// Less than this says too little about the direction.
constexpr int kLeastReadings = 5;

// A mean over some minutes, because one reading moves in steps of 0.06 °C.
struct Period {
    std::size_t from;  // ages in minutes
    std::size_t to;    // not included
};
constexpr std::array<Period, 9> kPeriods{{
    {0, 3}, {3, 6}, {6, 10}, {10, 15}, {15, 25}, {25, 40}, {40, 60}, {60, 90}, {90, 121},
}};
static_assert(kModelInputs == 2 * kPeriods.size());

bool Mean(const History& history, bool load, const Period& period, float& celsius) {
    std::int32_t sum = 0;
    std::int32_t count = 0;
    for (std::size_t age = period.from; age < period.to; ++age) {
        const std::int16_t value = load ? history.Load(age) : history.Air(age);
        if (value != History::kNone) {
            sum += value;
            ++count;
        }
    }
    if (count == 0) {
        return false;
    }
    celsius = static_cast<float>(sum) / (100.0F * static_cast<float>(count));
    return true;
}

}  // namespace

bool TrendPredictor::Predict(const History& history, Forecast& out) {
    double n = 0;
    double sum_x = 0;
    double sum_y = 0;
    double sum_xx = 0;
    double sum_xy = 0;
    for (std::size_t age = 0; age < std::min(minutes_, history.Size()); ++age) {
        const std::int16_t load = history.Load(age);
        if (load == History::kNone) {
            continue;
        }
        const double x = -static_cast<double>(age);
        n += 1;
        sum_x += x;
        sum_y += load;
        sum_xx += x * x;
        sum_xy += x * load;
    }
    if (n < kLeastReadings) {
        return false;
    }
    const double slope = (n * sum_xy - sum_x * sum_y) / (n * sum_xx - sum_x * sum_x);
    const double now = (sum_y - slope * sum_x) / n;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const double value = now + slope * kForecastMinutes[i];
        out[i] = static_cast<std::int16_t>(std::lround(std::clamp(value, -30'000.0, 30'000.0)));
    }
    return true;
}

bool RecentLoad(const History& history, float& celsius) {
    return Mean(history, true, kPeriods[0], celsius);
}

bool MakeModelInputs(const History& history, ModelInputs& out) {
    float now = 0;
    if (history.Size() < static_cast<std::size_t>(kLeastReadings) || !RecentLoad(history, now)) {
        return false;
    }
    // Loads as the difference with now, and air as the difference with the load: heat follows
    // differences. A period without readings gets the values of the one after it.
    std::size_t next = 0;
    out[next++] = now;
    float load = now;
    float air = now;
    for (const Period& period : kPeriods) {
        Mean(history, true, period, load);
        Mean(history, false, period, air);
        if (period.from > 0) {
            out[next++] = load - now;
        }
        out[next++] = air - load;
    }
    return true;
}

Warning ForecastWarner::Update(const Forecast* forecast) {
    Warning seen = Warning::kNone;
    if (forecast != nullptr) {
        // The first moment outside the limits decides, so a load that is warming up after a cold
        // spell gets the right warning.
        for (const std::int16_t celsius : *forecast) {
            if (celsius < limits_.low - settings_.margin) {
                seen = Warning::kColdSoon;
                break;
            }
            if (celsius > limits_.high + settings_.margin) {
                seen = Warning::kWarmSoon;
                break;
            }
        }
    }
    if (seen == warning_) {
        agreed_ = 0;
        candidate_ = warning_;
        return warning_;
    }
    agreed_ = seen == candidate_ ? agreed_ + 1 : 1;
    candidate_ = seen;
    if (agreed_ >= (seen == Warning::kNone ? settings_.stop_after : settings_.start_after)) {
        warning_ = seen;
        agreed_ = 0;
    }
    return warning_;
}

}  // namespace cold_chain
