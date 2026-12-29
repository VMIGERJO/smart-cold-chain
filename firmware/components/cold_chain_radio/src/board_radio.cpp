#include "cold_chain/board_radio.hpp"

#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace cold_chain {
namespace {

constexpr int kClock = 7;
constexpr int kFromRadio = 8;
constexpr int kToRadio = 9;
constexpr gpio_num_t kReceiverOn = GPIO_NUM_38;

}  // namespace

void StartBoardSpi() {
    spi_bus_config_t bus{};
    bus.sclk_io_num = kClock;
    bus.miso_io_num = kFromRadio;
    bus.mosi_io_num = kToRadio;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = 4000;  // a whole picture for the display is 3314 bytes
    ESP_ERROR_CHECK(spi_bus_initialize(kBoardSpi, &bus, SPI_DMA_CH_AUTO));

    // The radio must not think that it is selected while the display uses the bus.
    const auto select = static_cast<gpio_num_t>(kBoardRadioPins.select);
    const auto reset = static_cast<gpio_num_t>(kBoardRadioPins.reset);
    for (const gpio_num_t pin : {select, reset, kReceiverOn}) {
        gpio_set_level(pin, 1);
        gpio_config_t config{};
        config.pin_bit_mask = 1ULL << pin;
        config.mode = GPIO_MODE_OUTPUT;
        ESP_ERROR_CHECK(gpio_config(&config));
        gpio_sleep_sel_dis(pin);  // keep the level while the chip sleeps
    }
}

BoardRadioHal::BoardRadioHal() : EspHal(kClock, kFromRadio, kToRadio, kBoardSpi) {}

void BoardRadioHal::yield() { vTaskDelay(1); }

}  // namespace cold_chain
