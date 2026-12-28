#pragma once

#include <cstdint>

namespace cold_chain {

// The share of each hour that one device may transmit between 868.0 and 868.6 MHz, at up to 25 mW:
// 1%, so 36 seconds (EN 300 220-2 V3.3.1, band M).
inline constexpr std::uint32_t kDutyCyclePermille = 10;

// Keeps the airtime of one radio within a duty cycle (CC-09).
//
// Airtime is saved up: every hour adds three quarters of what the rules allow, and at most one
// quarter can be saved. No hour can then hold more than the two together, whenever it starts.
// Saving starts at zero, so a device that restarts all the time stays within the limit too,
// without having to remember anything.
class DutyCycle {
public:
    DutyCycle(std::uint32_t permille, std::uint64_t now_micros)
        : permille_(permille), updated_(now_micros) {}

    // Uses up the airtime for one message. Returns false, and uses nothing, if that is not saved
    // up yet. The message must then wait.
    bool Take(std::uint32_t airtime_micros, std::uint64_t now_micros);

    std::uint32_t SavedMicros(std::uint64_t now_micros);

private:
    void Update(std::uint64_t now_micros);

    std::uint32_t permille_;
    std::uint64_t updated_;
    // In 1/4000 of a microsecond, so that three quarters of a permille is a whole number.
    std::uint64_t saved_ = 0;
};

}  // namespace cold_chain
