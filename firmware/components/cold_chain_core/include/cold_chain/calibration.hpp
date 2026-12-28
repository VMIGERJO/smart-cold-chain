#pragma once

#include <array>
#include <cstdint>

#include "cold_chain/ds18b20.hpp"
#include "cold_chain/one_wire_bus.hpp"
#include "cold_chain/record.hpp"

namespace cold_chain {

// What the probe showed while a reference thermometer beside it showed the real temperature.
// Both in hundredths of a degree Celsius.
struct CalibrationPoint {
    std::int16_t measured = 0;
    std::int16_t reference = 0;

    bool operator==(const CalibrationPoint& other) const {
        return measured == other.measured && reference == other.reference;
    }
};

struct Calibration {
    ProbeId probe{};
    std::uint32_t unix_seconds = 0;  // when it was done
    std::array<CalibrationPoint, 3> points{};  // coldest first

    bool operator==(const Calibration& other) const {
        return probe == other.probe && unix_seconds == other.unix_seconds &&
               points == other.points;
    }
};

struct StoredCalibration {
    std::uint16_t number = kNotCalibrated;
    Calibration calibration;
};

enum class CalibrationStatus {
    kOk,
    kProbeFailed,         // a reading failed while measuring a point
    kNotSteady,           // the temperature was still changing
    kPointsTooClose,      // or not in order from cold to warm
    kCorrectionTooLarge,  // more likely a mistake or a broken probe
    kNoDate,
};

// Readings in the average of one point.
inline constexpr int kReadingsPerPoint = 10;

// Measures one point with the probe and the reference thermometer in the same place. Changes `out`
// only when it returns kOk.
CalibrationStatus MeasurePoint(Ds18b20& probe, Delay& delay, std::int16_t reference,
                               CalibrationPoint& out);

CalibrationStatus Check(const Calibration& calibration);

// Corrects a reading of the calibrated probe and notes the number of the calibration in it. Between
// two points the correction follows a straight line; outside them it stays that of the nearest.
// Returns the reading unchanged if it is a fault or if there is no calibration.
SensorReading Correct(const SensorReading& raw, const StoredCalibration& stored);

}  // namespace cold_chain
