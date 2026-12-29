#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <vector>

#include "cold_chain/lora.hpp"
#include "cold_chain/radio.hpp"

// Two radios within reach of each other, with a clock that only moves when a radio is busy or the
// test says so. Real range, noise and interference are not in here.
class SimulatedAir : public cold_chain::Clock {
public:
    enum Side { kDevice = 0, kGateway = 1 };

    struct Transmission {
        Side from;
        std::uint64_t start_micros;
        std::uint32_t airtime_micros;
    };

    SimulatedAir(const cold_chain::LoraSettings& lora, std::uint32_t seed)
        : lora_(lora), random_(seed) {}

    // Out of reach, every message is lost.
    void SetInReach(bool in_reach) { in_reach_ = in_reach; }
    // Loses this share of all messages, from 0 to 1.
    void SetLoss(double loss) { loss_ = loss; }
    // Lets this share of the messages arrive with 1 to 3 wrong bits. A real radio notices nearly
    // all of those by its own checksum.
    void SetCorruption(double corruption) { corruption_ = corruption; }
    void BreakNextSend() { break_next_send_ = true; }
    void Advance(std::uint64_t micros) { now_micros_ += micros; }

    // Tells someone else about everything that is sent, whether it arrives or not.
    void OnSend(std::function<void(const cold_chain::Message&)> listener) {
        listener_ = std::move(listener);
    }

    // What the gateway does while the device listens.
    void OnDeviceListens(std::function<void()> gateway) { gateway_ = std::move(gateway); }

    const std::vector<Transmission>& Transmissions() const { return transmissions_; }
    // The most airtime that one side used within any hour, in microseconds.
    std::uint64_t BusiestHour(Side side) const;
    // The airtime that one side used in the last hour.
    std::uint64_t LastHour(Side side) const;

    // Someone else, close by, sends this. It costs the two sides no airtime.
    void Intrude(Side to, const cold_chain::Message& message) { arrived_[to] = message; }

    std::uint64_t NowMicros() override { return now_micros_; }
    bool Send(Side from, const cold_chain::Message& message);
    bool Receive(Side to, cold_chain::Message& message, std::uint32_t timeout_ms);

private:
    bool Happens(double chance) {
        return std::uniform_real_distribution<double>(0, 1)(random_) < chance;
    }

    cold_chain::LoraSettings lora_;
    std::mt19937 random_;
    std::uint64_t now_micros_ = 0;
    bool in_reach_ = true;
    double loss_ = 0;
    double corruption_ = 0;
    bool break_next_send_ = false;
    std::function<void()> gateway_;
    std::function<void(const cold_chain::Message&)> listener_;
    std::optional<cold_chain::Message> arrived_[2];
    std::vector<Transmission> transmissions_;
};

class SimulatedRadio : public cold_chain::Radio {
public:
    SimulatedRadio(SimulatedAir& air, SimulatedAir::Side side) : air_(air), side_(side) {}

    bool Send(const cold_chain::Message& message) override { return air_.Send(side_, message); }
    bool Receive(cold_chain::Message& message, std::uint32_t timeout_ms) override {
        return air_.Receive(side_, message, timeout_ms);
    }

private:
    SimulatedAir& air_;
    SimulatedAir::Side side_;
};
