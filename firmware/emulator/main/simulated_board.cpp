#include "simulated_board.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "esp32s3/rom/ets_sys.h"
#include "esp_attr.h"
#include "esp_platform/psa_sha256.hpp"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/timer_group_reg.h"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

constexpr std::size_t kLcdPiece = 64;  // bytes in one line to the bench

std::string Hex(const std::uint8_t* data, std::size_t size) {
    constexpr char kDigits[] = "0123456789abcdef";
    std::string text;
    text.reserve(2 * size);
    for (std::size_t i = 0; i < size; ++i) {
        text += kDigits[data[i] >> 4U];
        text += kDigits[data[i] & 0x0FU];
    }
    return text;
}

bool FromHex(const std::string& text, Message& out) {
    if (text.size() % 2 != 0 || text.size() / 2 > out.bytes.size()) {
        return false;
    }
    out.size = text.size() / 2;
    for (std::size_t i = 0; i < out.size; ++i) {
        out.bytes[i] =
            static_cast<std::uint8_t>(std::strtoul(text.substr(2 * i, 2).c_str(), nullptr, 16));
    }
    return true;
}

// On a board the second processor core stays off. The emulator always runs it, in a loop that never
// waits, so it would never skip the time in which the first core has nothing to do.
IRAM_ATTR void Park() {
    while (true) {
        asm volatile("waiti 15");  // sleeps until an interrupt that nothing can block
    }
}

// QEMU has one watchdog for several chips, and takes over the settings only when this bit is written.
// The ESP32-S3 doesn't have it, so ESP-IDF doesn't write it, and the watchdog would never go off.
void ApplyWatchdogSettings() {
    constexpr std::uint32_t kConfigUpdate = 1U << 22U;
    constexpr std::uint32_t kKey = 0x50D83AA1;
    REG_WRITE(TIMG_WDTWPROTECT_REG(0), kKey);
    REG_WRITE(TIMG_WDTCONFIG0_REG(0), REG_READ(TIMG_WDTCONFIG0_REG(0)) | kConfigUpdate);
    REG_WRITE(TIMG_WDTWPROTECT_REG(0), 0);
}

}  // namespace

SimulatedBoard::SimulatedBoard() {
    ApplyWatchdogSettings();
    ets_set_appcpu_boot_addr(reinterpret_cast<std::uint32_t>(&Park));
    probes_.Add(kLoadProbe, 0);
    probes_.Add(kAirProbe, 0);
    bench_.Ask("boot " + std::to_string(static_cast<int>(esp_reset_reason())));
}

void SimulatedBoard::BeforeMinute() {
    const std::string answer = bench_.Ask("minute");
    double load = 0;
    double air = 0;
    char flags[8]{};
    double volts = 0;
    if (std::sscanf(answer.c_str(), "%lf %lf %lf %7[-laho]", &load, &air, &volts, flags) != 4) {
        throw std::logic_error("the bench answered " + answer);
    }
    const std::string set(flags);
    const auto has = [&set](char flag) { return set.find(flag) != std::string::npos; };
    probes_.SetTemperature(kLoadProbe, load);
    probes_.SetTemperature(kAirProbe, air);
    probes_.SetPlugged(kLoadProbe, !has('l'));
    probes_.SetPlugged(kAirProbe, !has('a'));
    model_.hangs = has('h');
    battery_.millivolts = static_cast<std::uint32_t>(volts * 1000);
    lid_is_open_ = has('o');

    // The first press comes after the measurement, and the others follow a second apart.
    std::int64_t from = esp_timer_get_time() + 5'000'000;
    for (std::size_t at = answer.find(';'); at != std::string::npos;) {
        const std::size_t end = answer.find(';', at + 1);
        const std::string command =
            answer.substr(at + 1, end == std::string::npos ? end : end - at - 1);
        if (command.rfind("say ", 0) == 0) {
            cable_.typed.push_back(command.substr(4));
        } else if (command.rfind("press ", 0) == 0) {
            const std::int64_t to = from + std::int64_t{std::atoi(command.c_str() + 6)} * 1000;
            const std::lock_guard<std::mutex> guard(button_mutex_);
            presses_.push_back({from, to});
            from = to + 1'000'000;
        } else {
            throw std::logic_error("unknown command " + command);
        }
        at = end;
    }
}

void SimulatedBoard::SetAlarmPins(const AlarmPins& pins) {
    bench_.Ask(std::string("pins ") + (pins.buzzer ? '1' : '0') + (pins.light ? '1' : '0'));
}

bool SimulatedBoard::ButtonIsDown() {
    const std::int64_t now = esp_timer_get_time();
    const std::lock_guard<std::mutex> guard(button_mutex_);
    while (!presses_.empty() && now >= presses_.front().to) {
        presses_.pop_front();
    }
    return !presses_.empty() && now >= presses_.front().from;
}

void SimulatedBoard::ProbeWait::WaitMs(std::uint32_t milliseconds) {
    vTaskDelay(pdMS_TO_TICKS(milliseconds) + 1);
    probes_.WaitMs(milliseconds);
}

ProbeNumbers SimulatedBoard::Numbers::Load() { return {kLoadProbe, kAirProbe}; }

SimulatedBoard::RadioChip::RadioChip(TestBench& bench) {
    on_send = [&bench](const Message& message, std::uint32_t) {
        bench.Ask("send " + Hex(message.bytes.data(), message.size));
    };
    on_listen = [&bench](Message& message, std::uint32_t timeout_ms) {
        const std::string answer = bench.Ask("listen " + std::to_string(timeout_ms));
        return answer != "-" && FromHex(answer, message);
    };
}

std::uint64_t SimulatedBoard::RadioChip::Now() {
    return static_cast<std::uint64_t>(esp_timer_get_time());
}

void SimulatedBoard::RadioChip::Wait(std::uint64_t micros) {
    vTaskDelay(pdMS_TO_TICKS((micros + 999) / 1000) + 1);
}

bool SimulatedBoard::DisplayWires::Send(const std::uint8_t* data, std::size_t size) {
    for (std::size_t at = 0; at < size; at += kLcdPiece) {
        bench_.Ask("lcd " + Hex(data + at, std::min(kLcdPiece, size - at)));
    }
    bench_.Ask("lcd");
    return true;
}

bool SimulatedBoard::Keyboard::Send(const Line& line) {
    bench_.Ask("said " + std::string(line.text.data(), line.size));
    return true;
}

bool SimulatedBoard::Keyboard::Receive(Line& line, std::uint32_t) {
    if (typed.empty()) {
        return false;
    }
    line.size = typed.front().copy(line.text.data(), line.text.size());
    typed.pop_front();
    return true;
}

SimulatedBoard::HangingModel::HangingModel() : model_(esp_platform::PsaSha256) {}

bool SimulatedBoard::HangingModel::Predict(const History& history, Forecast& out) {
    while (hangs) {
        // As a program that is stuck: it does nothing useful, and never waits.
    }
    return model_.Predict(history, out);
}
