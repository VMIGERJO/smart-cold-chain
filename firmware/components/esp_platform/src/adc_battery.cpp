#include "esp_platform/adc_battery.hpp"

#include "esp_adc/adc_cali_scheme.h"
#include "esp_err.h"

namespace esp_platform {
namespace {

constexpr int kSamples = 16;
constexpr int kDivider = 2;

}  // namespace

AdcBattery::AdcBattery(int pin) {
    adc_unit_t unit{};
    ESP_ERROR_CHECK(adc_oneshot_io_to_channel(pin, &unit, &channel_));
    adc_oneshot_unit_init_cfg_t unit_config{};
    unit_config.unit_id = unit;
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_config, &unit_));
    // The widest range, up to about 3.1 V.
    adc_oneshot_chan_cfg_t channel_config{};
    channel_config.atten = ADC_ATTEN_DB_12;
    channel_config.bitwidth = ADC_BITWIDTH_DEFAULT;
    ESP_ERROR_CHECK(adc_oneshot_config_channel(unit_, channel_, &channel_config));
    // Uses the correction that the factory measured for this chip and stored in it.
    adc_cali_curve_fitting_config_t calibration{};
    calibration.unit_id = unit;
    calibration.chan = channel_;
    calibration.atten = ADC_ATTEN_DB_12;
    calibration.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_curve_fitting(&calibration, &calibration_) != ESP_OK) {
        calibration_ = nullptr;  // an uncorrected voltage could warn too late, so there is none
    }
}

bool AdcBattery::Read(std::uint32_t& millivolts) {
    if (calibration_ == nullptr) {
        return false;
    }
    int sum = 0;
    for (int i = 0; i < kSamples; ++i) {
        int sample = 0;
        if (adc_oneshot_get_calibrated_result(unit_, calibration_, channel_, &sample) != ESP_OK) {
            return false;
        }
        sum += sample;
    }
    millivolts = static_cast<std::uint32_t>(sum) * kDivider / kSamples;
    return true;
}

}  // namespace esp_platform
