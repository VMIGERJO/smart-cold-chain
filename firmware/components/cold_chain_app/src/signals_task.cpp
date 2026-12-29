#include "signals_task.hpp"

#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/task.h"

namespace cold_chain {
namespace {

constexpr std::uint32_t kPeriodMs = 50;
constexpr std::uint32_t kStackBytes = 4096;

}  // namespace

void SignalsTask::Start() {
    presses_ = xQueueCreate(4, sizeof(Press));
    const auto run = [](void* self) { static_cast<SignalsTask*>(self)->Run(); };
    const UBaseType_t priority = uxTaskPriorityGet(nullptr) + 1;
    if (presses_ == nullptr ||
        xTaskCreate(run, "signals", kStackBytes, this, priority, nullptr) != pdPASS) {
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    }
}

void SignalsTask::Set(const Signals& signals) {
    sound_ = signals.sound;
    light_ = signals.light;
}

Press SignalsTask::WaitForPress(std::uint32_t timeout_ms) {
    Press press = Press::kNone;
    xQueueReceive(presses_, &press, pdMS_TO_TICKS(timeout_ms));
    return press;
}

void SignalsTask::Run() {
    Button button;
    AlarmPins shown;
    board_.SetAlarmPins(shown);
    TickType_t wake = xTaskGetTickCount();
    while (true) {
        const auto now = static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
        const Press press = button.Update(board_.ButtonIsDown(), now);
        if (press != Press::kNone) {
            sound_ = false;  // at once, also if the main task is busy
            xQueueSend(presses_, &press, 0);
        }
        lid_.Update(board_.LidContact(), now);
        const AlarmPins pins = PinsAt({sound_, light_, ""}, now);
        if (!(pins == shown)) {
            shown = pins;
            board_.SetAlarmPins(pins);
        }
        xTaskDelayUntil(&wake, pdMS_TO_TICKS(kPeriodMs));
    }
}

}  // namespace cold_chain
