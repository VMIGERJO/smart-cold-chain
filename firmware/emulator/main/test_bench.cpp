#include "test_bench.hpp"

#include "driver/uart.h"
#include "esp_err.h"

namespace {

constexpr uart_port_t kPort = UART_NUM_1;

}  // namespace

TestBench::TestBench() {
    uart_config_t config{};
    config.baud_rate = 3'000'000;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(kPort, 2048, 0, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(kPort, &config));
}

std::string TestBench::Ask(const std::string& question) {
    const std::lock_guard<std::mutex> guard(mutex_);
    const std::string line = question + '\n';
    uart_write_bytes(kPort, line.data(), line.size());
    std::string answer;
    while (true) {
        char character = 0;
        // Never sleeps: the emulator would skip that time, and the watchdog would go off while the
        // bench is still thinking.
        if (uart_read_bytes(kPort, &character, 1, 0) != 1) {
            continue;
        }
        if (character == '\n') {
            return answer;
        }
        answer += character;
    }
}
