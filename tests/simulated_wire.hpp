#pragma once

#include <cstdint>
#include <random>

#include "cold_chain/pin_one_wire.hpp"
#include "simulated_probes.hpp"

// The wire between the pin and the probes, seen as voltages and microseconds. It turns pulses into
// bytes for SimulatedProbes, and throws std::logic_error on a pulse that the datasheet of the
// DS18B20 does not allow.
class SimulatedWire : public cold_chain::WirePin {
public:
    // The probes react at a different moment for every seed, within the limits of the datasheet.
    SimulatedWire(SimulatedProbes& probes, std::uint32_t seed) : probes_(probes), random_(seed) {}

    void PullLow() override;
    void Release() override;
    bool IsHigh() override;
    void WaitMicros(std::uint32_t micros) override {
        now_ += micros + (is_low_ && !exact_ ? interruption_ : 0);
    }
    void BeginExact() override;
    void EndExact() override;

    // Another task takes the processor this long whenever it is allowed to.
    void SetInterruption(std::uint32_t micros) { interruption_ = micros; }
    std::uint32_t LongestExact() const { return longest_exact_; }

private:
    std::uint32_t Between(std::uint32_t low, std::uint32_t high) {
        return low + static_cast<std::uint32_t>(random_() % (high - low + 1));
    }
    void AfterReset();
    void ReadSlot();
    void WriteSlot(bool bit);

    SimulatedProbes& probes_;
    std::mt19937 random_;
    std::uint64_t now_ = 0;
    std::uint64_t low_since_ = 0;
    std::uint64_t slot_ends_ = 0;
    std::uint64_t exact_since_ = 0;
    bool is_low_ = false;
    bool exact_ = false;
    std::uint32_t interruption_ = 0;
    std::uint32_t longest_exact_ = 0;

    // When a probe pulls the wire low.
    std::uint64_t probe_low_from_ = 0;
    std::uint64_t probe_low_until_ = 0;

    unsigned bits_ = 0;
    unsigned byte_ = 0;
};
