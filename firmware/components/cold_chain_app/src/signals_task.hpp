#pragma once

#include <atomic>

#include "cold_chain/logger_app.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

namespace cold_chain {

// Drives the buzzer and the light, and reads the button and the lid, in a task of its own. The alarm
// therefore goes on while the main task waits for the radio, or hangs until the watchdog restarts
// the chip.
class SignalsTask : public AlarmOutput {
public:
    explicit SignalsTask(LoggerBoard& board) : board_(board) {}

    void Start();
    void Set(const Signals& signals) override;
    // Waits for a press. Returns kNone if there was none in time.
    Press WaitForPress(std::uint32_t timeout_ms);
    LidSensor& Lid() { return lid_; }

private:
    [[noreturn]] void Run();

    LoggerBoard& board_;
    LidWatch lid_;
    std::atomic<bool> sound_{false};
    std::atomic<bool> light_{false};
    QueueHandle_t presses_ = nullptr;
};

}  // namespace cold_chain
