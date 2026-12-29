#include "esp_platform/chip_clock.hpp"

#include <sys/time.h>

#include <ctime>

#include "esp_attr.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace esp_platform {
namespace {

// An unlikely value, because after a power cut this memory holds random bits.
constexpr std::uint32_t kSet = 0xC10C5E70;
RTC_NOINIT_ATTR std::uint32_t clock_note;

}  // namespace

ChipClock::ChipClock() {
    if (esp_reset_reason() == ESP_RST_POWERON) {
        clock_note = 0;
    }
}

bool ChipClock::IsSet() { return clock_note == kSet; }

std::uint32_t ChipClock::Seconds() { return static_cast<std::uint32_t>(time(nullptr)); }

void ChipClock::Set(std::uint32_t unix_seconds) {
    timeval now{};
    now.tv_sec = unix_seconds;
    if (settimeofday(&now, nullptr) == 0) {
        clock_note = kSet;
    }
}

std::uint64_t ChipTimer::NowMicros() { return static_cast<std::uint64_t>(esp_timer_get_time()); }

void TaskDelay::WaitMs(std::uint32_t milliseconds) {
    // One tick more, because the first one may be almost over.
    vTaskDelay(pdMS_TO_TICKS(milliseconds) + 1);
}

}  // namespace esp_platform
