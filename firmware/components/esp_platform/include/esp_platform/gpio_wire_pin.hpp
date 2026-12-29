#pragma once

#include "cold_chain/pin_one_wire.hpp"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace esp_platform {

// The pin with the probes, as an open drain: the chip pulls it low or leaves it alone.
class GpioWirePin : public cold_chain::WirePin {
public:
    explicit GpioWirePin(gpio_num_t pin);

    void PullLow() override;
    void Release() override;
    bool IsHigh() override;
    void WaitMicros(std::uint32_t micros) override;
    void BeginExact() override;
    void EndExact() override;

private:
    gpio_num_t pin_;
    portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace esp_platform
