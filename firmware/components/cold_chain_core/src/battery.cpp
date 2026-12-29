#include "cold_chain/battery.hpp"

#include <algorithm>

namespace cold_chain {

void BatteryWatch::Measure(BatteryGauge& gauge, Reading& reading) {
    std::uint32_t millivolts = 0;
    reading.battery = kBatteryNotMeasured;
    if (gauge.Read(millivolts)) {
        low_readings_ = millivolts < kLowMillivolts ? low_readings_ + 1 : 0;
        if (low_readings_ >= kLowReadings) {
            low_readings_ = kLowReadings;
            is_low_ = true;
        } else if (millivolts >= kFineMillivolts) {
            is_low_ = false;
        }
        // An empty pack still counts as measured.
        const std::uint32_t steps =
            (millivolts + kBatteryStepMillivolts / 2) / kBatteryStepMillivolts;
        reading.battery = static_cast<std::uint8_t>(std::clamp<std::uint32_t>(steps, 1, UINT8_MAX));
    }
    reading.battery_is_low = is_low_;
}

}  // namespace cold_chain
