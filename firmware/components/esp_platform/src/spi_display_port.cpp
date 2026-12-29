#include "esp_platform/spi_display_port.hpp"

#include "esp_err.h"

namespace esp_platform {

SpiDisplayPort::SpiDisplayPort(spi_host_device_t bus, gpio_num_t select) {
    spi_device_interface_config_t config{};
    config.clock_speed_hz = 1'000'000;  // the display takes up to 1.1 MHz
    config.spics_io_num = select;
    // The select pin is active high, at least 3 µs before the data and 1 µs after it.
    config.flags = SPI_DEVICE_POSITIVE_CS | SPI_DEVICE_BIT_LSBFIRST | SPI_DEVICE_HALFDUPLEX;
    config.cs_ena_pretrans = 4;
    config.cs_ena_posttrans = 2;
    config.queue_size = 1;
    ESP_ERROR_CHECK(spi_bus_add_device(bus, &config, &device_));
    gpio_sleep_sel_dis(select);
}

bool SpiDisplayPort::Send(const std::uint8_t* data, std::size_t size) {
    spi_transaction_t transaction{};
    transaction.length = size * 8;
    transaction.tx_buffer = data;
    return spi_device_transmit(device_, &transaction) == ESP_OK;
}

}  // namespace esp_platform
