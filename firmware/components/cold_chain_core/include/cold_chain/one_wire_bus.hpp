#pragma once

#include <cstdint>

namespace cold_chain {

// The 1-Wire bus: one data wire that several probes share. The chip and the test simulator each
// implement this.
class OneWireBus {
public:
    OneWireBus() = default;
    virtual ~OneWireBus() = default;
    OneWireBus(const OneWireBus&) = delete;
    OneWireBus& operator=(const OneWireBus&) = delete;

    // Starts a new exchange. Returns false if no probe answers, or if the wire is stuck low.
    virtual bool Reset() = 0;
    // Bits travel lowest first.
    virtual void WriteByte(std::uint8_t byte) = 0;
    // Reads 0xFF when no probe drives the wire.
    virtual std::uint8_t ReadByte() = 0;
};

class Delay {
public:
    Delay() = default;
    virtual ~Delay() = default;
    Delay(const Delay&) = delete;
    Delay& operator=(const Delay&) = delete;

    virtual void WaitMs(std::uint32_t milliseconds) = 0;
};

}  // namespace cold_chain
