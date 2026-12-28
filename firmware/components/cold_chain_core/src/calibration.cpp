#include "cold_chain/calibration.hpp"

#include <algorithm>

namespace cold_chain {
namespace {

// All in hundredths of a degree.
constexpr std::int32_t kSmallestGap = 500;
// The most that the DS18B20 datasheet allows a probe to be off, anywhere in its range.
constexpr std::int32_t kLargestCorrection = 200;

// Two steps of the probe, which can flicker by one step in each direction.
constexpr std::int32_t kSteadyRange = 13;

std::int32_t CorrectionAt(const CalibrationPoint& point) { return point.reference - point.measured; }

// Rounds to the nearest whole number, halves away from zero. `divisor` must be positive.
std::int32_t DivideRounded(std::int32_t value, std::int32_t divisor) {
    const std::int32_t half = divisor / 2;
    return (value + (value < 0 ? -half : half)) / divisor;
}

}  // namespace

CalibrationStatus MeasurePoint(Ds18b20& probe, Delay& delay, std::int16_t reference,
                               CalibrationPoint& out) {
    std::int32_t sum = 0;
    std::int16_t lowest = INT16_MAX;
    std::int16_t highest = INT16_MIN;
    for (int i = 0; i < kReadingsPerPoint; ++i) {
        probe.Start();
        delay.WaitMs(kConversionMs);
        const SensorReading reading = probe.Read();
        if (reading.status != SensorStatus::kOk) {
            return CalibrationStatus::kProbeFailed;
        }
        sum += reading.centi_celsius;
        lowest = std::min(lowest, reading.centi_celsius);
        highest = std::max(highest, reading.centi_celsius);
    }
    if (highest - lowest > kSteadyRange) {
        return CalibrationStatus::kNotSteady;
    }
    out = {static_cast<std::int16_t>(DivideRounded(sum, kReadingsPerPoint)), reference};
    return CalibrationStatus::kOk;
}

CalibrationStatus Check(const Calibration& calibration) {
    if (calibration.unix_seconds == 0) {
        return CalibrationStatus::kNoDate;
    }
    const auto& points = calibration.points;
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (points[i].measured - points[i - 1].measured < kSmallestGap ||
            points[i].reference - points[i - 1].reference < kSmallestGap) {
            return CalibrationStatus::kPointsTooClose;
        }
    }
    for (const CalibrationPoint& point : points) {
        const std::int32_t correction = CorrectionAt(point);
        if (correction > kLargestCorrection || correction < -kLargestCorrection) {
            return CalibrationStatus::kCorrectionTooLarge;
        }
    }
    return CalibrationStatus::kOk;
}

SensorReading Correct(const SensorReading& raw, const StoredCalibration& stored) {
    if (raw.status != SensorStatus::kOk || stored.number == kNotCalibrated) {
        return raw;
    }
    const auto& points = stored.calibration.points;
    const std::int32_t measured =
        std::clamp(raw.centi_celsius, points.front().measured, points.back().measured);
    const std::size_t upper = measured < points[1].measured ? 1 : 2;
    const CalibrationPoint& from = points[upper - 1];
    const CalibrationPoint& to = points[upper];
    // Divided only once, at the end, so that nothing is rounded twice.
    const std::int32_t width = to.measured - from.measured;
    const std::int32_t correction = DivideRounded(
        CorrectionAt(from) * (to.measured - measured) + CorrectionAt(to) * (measured - from.measured),
        width);
    return {static_cast<std::int16_t>(raw.centi_celsius + correction), SensorStatus::kOk,
            stored.number};
}

}  // namespace cold_chain
