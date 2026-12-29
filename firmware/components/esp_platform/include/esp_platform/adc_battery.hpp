#pragma once

#include "cold_chain/battery.hpp"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_oneshot.h"

namespace esp_platform {

// Measures the battery pack through a divider of two equal resistors, because the pin takes at most
// 3.3 V. A capacitor beside the pin holds the voltage still while the chip measures: the resistors
// are large to save the battery, and would be too slow to do it.
class AdcBattery : public cold_chain::BatteryGauge {
public:
    // A pin of the first converter. Stops the program if the pin can't measure.
    explicit AdcBattery(int pin);

    bool Read(std::uint32_t& millivolts) override;

private:
    adc_oneshot_unit_handle_t unit_ = nullptr;
    adc_cali_handle_t calibration_ = nullptr;
    adc_channel_t channel_{};
};

}  // namespace esp_platform
