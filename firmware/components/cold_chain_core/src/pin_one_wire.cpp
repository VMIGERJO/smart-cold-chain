#include "cold_chain/pin_one_wire.hpp"

namespace cold_chain {
namespace {

// Microseconds, inside the limits of the DS18B20 datasheet.
constexpr std::uint32_t kReset = 480;             // at least 480
constexpr std::uint32_t kPresenceSample = 70;     // probes answer from 60 to at least 75 after it
constexpr std::uint32_t kAfterPresence = 410;     // the whole answer takes at least 480
constexpr std::uint32_t kShortLow = 6;            // 1 to 15
constexpr std::uint32_t kLongLow = 60;            // 60 to 120
constexpr std::uint32_t kReadSample = 9;          // the value is there until 15 after the start
constexpr std::uint32_t kSlot = 70;               // at least 60, and 1 to recover
constexpr std::uint32_t kRise = 5;                // for the resistor to pull the wire up

}  // namespace

bool PinOneWire::Reset() {
    pin_.Release();
    pin_.WaitMicros(kRise);
    if (!pin_.IsHigh()) {
        return false;  // shorted
    }
    pin_.PullLow();
    pin_.WaitMicros(kReset);
    pin_.BeginExact();
    pin_.Release();
    pin_.WaitMicros(kPresenceSample);
    const bool answered = !pin_.IsHigh();
    pin_.EndExact();
    pin_.WaitMicros(kAfterPresence);
    // A probe has let go of the wire by now. If it is still low, something else holds it.
    return answered && pin_.IsHigh();
}

void PinOneWire::WriteBit(bool bit) {
    const std::uint32_t low = bit ? kShortLow : kLongLow;
    pin_.BeginExact();
    pin_.PullLow();
    pin_.WaitMicros(low);
    pin_.Release();
    pin_.EndExact();
    pin_.WaitMicros(kSlot - low);
}

bool PinOneWire::ReadBit() {
    pin_.BeginExact();
    pin_.PullLow();
    pin_.WaitMicros(kShortLow);
    pin_.Release();
    pin_.WaitMicros(kReadSample - kShortLow);
    const bool bit = pin_.IsHigh();
    pin_.EndExact();
    pin_.WaitMicros(kSlot - kReadSample);
    return bit;
}

void PinOneWire::WriteByte(std::uint8_t byte) {
    for (unsigned i = 0; i < 8; ++i) {
        WriteBit(((static_cast<unsigned>(byte) >> i) & 1U) != 0);
    }
}

std::uint8_t PinOneWire::ReadByte() {
    unsigned byte = 0;
    for (unsigned i = 0; i < 8; ++i) {
        byte |= (ReadBit() ? 1U : 0U) << i;
    }
    return static_cast<std::uint8_t>(byte);
}

}  // namespace cold_chain
