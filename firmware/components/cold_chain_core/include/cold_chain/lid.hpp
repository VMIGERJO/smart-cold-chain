#pragma once

#include <atomic>
#include <cstdint>

#include "cold_chain/record.hpp"

namespace cold_chain {

// What the logger wants to know about the lid.
class LidSensor {
public:
    LidSensor() = default;
    virtual ~LidSensor() = default;
    LidSensor(const LidSensor&) = delete;
    LidSensor& operator=(const LidSensor&) = delete;

    virtual bool IsOpen() = 0;

    // The lid since the last call, for the next record. An opening between two readings counts, also
    // if the lid is closed again.
    virtual Lid Take() = 0;
};

// Turns the level of the pin into the state of the lid.
//
// The switch is a reed switch: two thin metal strips that a magnet in the lid pulls together. It
// connects the pin to ground, so a closed lid gives a low pin. A broken wire looks like an open lid,
// which someone will notice; the other way round it would hide every opening.
class LidWatch : public LidSensor {
public:
    // A level counts after this long. Contacts bounce, and a bump on the road can move the magnet.
    static constexpr std::uint32_t kSteadyMs = 200;

    // Call at least every 50 ms, from any task. `now_ms` may start again at zero.
    void Update(bool contact, std::uint32_t now_ms);

    bool IsOpen() override { return state_ == Lid::kOpened; }
    Lid Take() override;

private:
    // Only the task that calls Update uses these.
    bool seen_ = false;
    bool contact_ = false;
    std::uint32_t since_ = 0;

    std::atomic<Lid> state_{Lid::kUnknown};
    std::atomic<bool> was_open_{false};
};

}  // namespace cold_chain
