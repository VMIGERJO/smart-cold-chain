#include "esp_platform/usb_lines.hpp"

#include <algorithm>

#include "driver/usb_serial_jtag.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

namespace esp_platform {

UsbLines::UsbLines() {
    usb_serial_jtag_driver_config_t config{};
    config.tx_buffer_size = 512;
    config.rx_buffer_size = 512;
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));
}

bool UsbLines::Send(const cold_chain::Line& line) {
    if (!usb_serial_jtag_is_connected()) {
        return false;
    }
    std::array<char, cold_chain::kMaxLine + 1> text{};
    std::copy_n(line.text.begin(), line.size, text.begin());
    text[line.size] = '\n';
    // The buffer takes a line whole or not at all.
    return usb_serial_jtag_write_bytes(text.data(), line.size + 1, pdMS_TO_TICKS(100)) ==
           static_cast<int>(line.size + 1);
}

bool UsbLines::Receive(cold_chain::Line& line, std::uint32_t timeout_ms) {
    const std::int64_t end = esp_timer_get_time() + std::int64_t{timeout_ms} * 1000;
    while (true) {
        const std::int64_t left = std::max<std::int64_t>(end - esp_timer_get_time(), 0);
        char character = 0;
        const int count = usb_serial_jtag_read_bytes(
            &character, 1, pdMS_TO_TICKS(static_cast<std::uint32_t>(left / 1000)));
        if (count == 1 && reader_.Add(character, line)) {
            return true;
        }
        if (count != 1 && left < 1000) {
            return false;
        }
    }
}

}  // namespace esp_platform
