#pragma once

#include "cold_chain/device.hpp"
#include "cold_chain/one_wire_bus.hpp"
#include "device_kit/radio.hpp"

namespace esp_platform {

// The clock of the chip. It runs on through a restart. Whether it was set is noted in memory that
// also keeps its contents then.
class ChipClock : public cold_chain::WallClock {
public:
    ChipClock();
    bool IsSet() override;
    std::uint32_t Seconds() override;
    void Set(std::uint32_t unix_seconds) override;
};

// Microseconds since the start.
class ChipTimer : public cold_chain::Clock {
public:
    std::uint64_t NowMicros() override;
};

// Gives the processor to other tasks, or lets it sleep, while waiting.
class TaskDelay : public cold_chain::Delay {
public:
    void WaitMs(std::uint32_t milliseconds) override;
};

}  // namespace esp_platform
