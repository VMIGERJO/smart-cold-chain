#pragma once

#include <cstdint>

#include "cold_chain/one_wire_bus.hpp"

namespace cold_chain {

// The pin that the probes are connected to. A resistor pulls the wire high; the chip and the
// probes can only pull it low. The chip and the test simulator each implement this.
class WirePin {
public:
    WirePin() = default;
    virtual ~WirePin() = default;
    WirePin(const WirePin&) = delete;
    WirePin& operator=(const WirePin&) = delete;

    virtual void PullLow() = 0;
    virtual void Release() = 0;
    virtual bool IsHigh() = 0;
    virtual void WaitMicros(std::uint32_t micros) = 0;

    // Between these two, nothing else may use the processor: 20 µs too late is a wrong bit.
    virtual void BeginExact() = 0;
    virtual void EndExact() = 0;
};

// 1-Wire made from a plain pin. Every bit starts with a low pulse from the chip, and its length or
// what the probe does right after it is the value.
class PinOneWire : public OneWireBus {
public:
    // `pin` must outlive the bus.
    explicit PinOneWire(WirePin& pin) : pin_(pin) {}

    bool Reset() override;
    void WriteByte(std::uint8_t byte) override;
    std::uint8_t ReadByte() override;

private:
    void WriteBit(bool bit);
    bool ReadBit();

    WirePin& pin_;
};

}  // namespace cold_chain
