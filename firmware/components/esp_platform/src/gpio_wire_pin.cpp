#include "esp_platform/gpio_wire_pin.hpp"

#include "esp_rom_sys.h"

namespace esp_platform {

GpioWirePin::GpioWirePin(gpio_num_t pin) : pin_(pin) {
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << pin;
    config.mode = GPIO_MODE_INPUT_OUTPUT_OD;
    gpio_set_level(pin, 1);
    ESP_ERROR_CHECK(gpio_config(&config));
    gpio_sleep_sel_dis(pin);
}

void GpioWirePin::PullLow() { gpio_set_level(pin_, 0); }
void GpioWirePin::Release() { gpio_set_level(pin_, 1); }
bool GpioWirePin::IsHigh() { return gpio_get_level(pin_) != 0; }
void GpioWirePin::WaitMicros(std::uint32_t micros) { esp_rom_delay_us(micros); }
void GpioWirePin::BeginExact() { taskENTER_CRITICAL(&lock_); }
void GpioWirePin::EndExact() { taskEXIT_CRITICAL(&lock_); }

}  // namespace esp_platform
