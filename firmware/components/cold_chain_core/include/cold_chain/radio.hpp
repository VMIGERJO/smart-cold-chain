#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cold_chain {

class Clock {
public:
    Clock() = default;
    virtual ~Clock() = default;
    Clock(const Clock&) = delete;
    Clock& operator=(const Clock&) = delete;

    // Microseconds since some moment. Never goes back while the device has power.
    virtual std::uint64_t NowMicros() = 0;
};

// The longest message a LoRa radio can send.
inline constexpr std::size_t kMaxMessageSize = 255;

struct Message {
    std::array<std::uint8_t, kMaxMessageSize> bytes{};
    std::size_t size = 0;
};

// A radio that sends or listens, but never both at once. The chip and the test simulator each
// implement this.
class Radio {
public:
    Radio() = default;
    virtual ~Radio() = default;
    Radio(const Radio&) = delete;
    Radio& operator=(const Radio&) = delete;

    // Returns when the message is out. False means that the radio failed; true does not mean that
    // anyone heard it.
    virtual bool Send(const Message& message) = 0;

    // Waits for one message. Returns false if none arrived in time.
    virtual bool Receive(Message& message, std::uint32_t timeout_ms) = 0;
};

}  // namespace cold_chain
