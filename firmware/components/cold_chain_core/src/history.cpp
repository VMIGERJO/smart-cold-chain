#include "cold_chain/history.hpp"

namespace cold_chain {
namespace {

std::int16_t Value(const SensorReading& reading) {
    return reading.status == SensorStatus::kOk ? reading.centi_celsius : History::kNone;
}

}  // namespace

void History::Push(std::int16_t load, std::int16_t air) {
    newest_ = (newest_ + 1) % kMinutes;
    load_[newest_] = load;
    air_[newest_] = air;
    count_ = count_ < kMinutes ? count_ + 1 : count_;
}

void History::Add(std::uint32_t unix_seconds, const SensorReading& load, const SensorReading& air) {
    const std::uint32_t minute = unix_seconds / 60;
    if (count_ > 0) {
        if (minute <= minute_ || minute - minute_ >= kMinutes) {
            Clear();
        } else {
            for (std::uint32_t missed = minute_ + 1; missed < minute; ++missed) {
                Push(kNone, kNone);
            }
        }
    }
    minute_ = minute;
    Push(Value(load), Value(air));
}

}  // namespace cold_chain
