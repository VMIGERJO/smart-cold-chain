#pragma once

#include "cold_chain/sharp_display.hpp"
#include "driver/gpio.h"
#include "driver/spi_master.h"

namespace esp_platform {

// The display on an SPI bus that was started before.
class SpiDisplayPort : public cold_chain::DisplayPort {
public:
    SpiDisplayPort(spi_host_device_t bus, gpio_num_t select);
    bool Send(const std::uint8_t* data, std::size_t size) override;

private:
    spi_device_handle_t device_ = nullptr;
};

}  // namespace esp_platform
