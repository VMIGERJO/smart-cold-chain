#pragma once

#include <cstdint>

#include "cold_chain/forecast.hpp"

namespace cold_chain {

// Keeps a model that hangs or crashes from stopping the device again and again (CC-08).
//
// The watchdog of the chip restarts the device when the model never finishes. Without a note it
// would call the same model a minute later, and hang again. So a note goes into memory that keeps
// its contents through a restart, but not through a power cut. If a start finds that the device was
// inside the model, the model stays off until the power has been away.
class GuardedPredictor : public Predictor {
public:
    // `note` holds anything after a power cut, and must keep its value through any other restart.
    GuardedPredictor(Predictor& predictor, volatile std::uint32_t& note);

    bool Predict(const History& history, Forecast& out) override;
    bool IsOff() const { return off_; }

private:
    // Unlikely values, because after a power cut the memory holds random bits.
    static constexpr std::uint32_t kInside = 0x4D0DE1B5;
    static constexpr std::uint32_t kOff = 0x4D0DE0FF;

    Predictor& predictor_;
    volatile std::uint32_t& note_;
    bool off_;
};

}  // namespace cold_chain
