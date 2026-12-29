#pragma once

#include <cstdint>

#include "cold_chain/record.hpp"

namespace cold_chain {

// The voltage of the battery pack.
class BatteryGauge {
public:
    BatteryGauge() = default;
    virtual ~BatteryGauge() = default;
    BatteryGauge(const BatteryGauge&) = delete;
    BatteryGauge& operator=(const BatteryGauge&) = delete;

    // In millivolts, over the whole pack. Returns false if it could not be measured.
    virtual bool Read(std::uint32_t& millivolts) = 0;
};

// Warns that the three AA cells are almost empty.
//
// These cells (Energizer L91, lithium iron disulfide) keep nearly the same voltage until the end.
// The maker's curve for 1 mA at 21 °C stays near 1.7 V per cell for the first half, near 1.5 V for
// most of the rest, passes 1.45 V with about 150 of 3480 hours left and then falls steeply.
// docs/battery.md has the source, and what is not known: our cells give short pulses, not a steady
// 1 mA, and a cold cell reads lower. The level is an estimate until a real pack was emptied.
class BatteryWatch {
public:
    static constexpr std::uint32_t kLowMillivolts = 3 * 1'450;
    // A low battery is only fine again after someone changed the cells.
    static constexpr std::uint32_t kFineMillivolts = 3 * 1'550;
    // This many in a row, because one can fall just after a radio message.
    static constexpr int kLowReadings = 3;

    // Call for every reading. Fills in the voltage and the warning.
    void Measure(BatteryGauge& gauge, Reading& reading);

    // After a restart: continues with the warning of the last stored record.
    void Resume(bool is_low) { is_low_ = is_low; }

    bool IsLow() const { return is_low_; }

private:
    int low_readings_ = 0;
    bool is_low_ = false;
};

}  // namespace cold_chain
