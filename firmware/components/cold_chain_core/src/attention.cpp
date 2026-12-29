#include "cold_chain/attention.hpp"

namespace cold_chain {

Press Button::Update(bool down, std::uint32_t now_ms) {
    if (down != level_) {
        level_ = down;
        level_since_ = now_ms;
    }
    if (level_ != pressed_ && now_ms - level_since_ >= kBounceMs) {
        pressed_ = level_;
        if (!pressed_) {
            return counted_ ? Press::kNone : Press::kShort;
        }
        counted_ = false;
        pressed_since_ = level_since_;
    }
    if (pressed_ && !counted_ && now_ms - pressed_since_ >= kLongMs) {
        counted_ = true;
        return Press::kLong;
    }
    return Press::kNone;
}

AlarmPins PinsAt(const Signals& signals, std::uint32_t now_ms) {
    const bool on = now_ms % 1'000 < 500;
    return {signals.sound && on, signals.light && on};
}

}  // namespace cold_chain
