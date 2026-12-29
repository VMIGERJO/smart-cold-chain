#pragma once

#include <cstdint>

#include "cold_chain/alarm.hpp"

namespace cold_chain {

enum class Press : std::uint8_t { kNone, kShort, kLong };

// Turns the level of the button's pin into presses. A contact bounces: for some milliseconds it
// opens and closes many times.
class Button {
public:
    static constexpr std::uint32_t kBounceMs = 30;
    static constexpr std::uint32_t kLongMs = 2'000;

    // Call at least every 50 ms. A short press counts when the button is let go, and a long one as
    // soon as it has lasted long enough. `now_ms` may start again at zero.
    Press Update(bool down, std::uint32_t now_ms);

private:
    bool level_ = false;    // the last level seen
    bool pressed_ = false;  // the level that lasted
    bool counted_ = false;  // as a long press
    std::uint32_t level_since_ = 0;
    std::uint32_t pressed_since_ = 0;
};

// What the pins of the buzzer and the light should be.
struct AlarmPins {
    bool buzzer = false;
    bool light = false;

    bool operator==(const AlarmPins& other) const {
        return buzzer == other.buzzer && light == other.light;
    }
};

// Half a second on, half a second off: more noticeable than a steady tone, and it saves the battery.
AlarmPins PinsAt(const Signals& signals, std::uint32_t now_ms);

// The level for the pin of the buzzer. The module sounds while that pin is low.
constexpr int BuzzerLevel(const AlarmPins& pins) { return pins.buzzer ? 0 : 1; }

// Whoever drives the buzzer and the light. On the chip that is a task of its own, so that the alarm
// goes on while the logger measures, sends or hangs.
class AlarmOutput {
public:
    AlarmOutput() = default;
    virtual ~AlarmOutput() = default;
    AlarmOutput(const AlarmOutput&) = delete;
    AlarmOutput& operator=(const AlarmOutput&) = delete;

    virtual void Set(const Signals& signals) = 0;
};

}  // namespace cold_chain
