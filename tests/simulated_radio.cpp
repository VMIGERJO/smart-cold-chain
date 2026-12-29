#include "simulated_radio.hpp"

#include <algorithm>

namespace {
constexpr std::uint64_t kHour = 3'600'000'000;
}

bool SimulatedAir::Send(Side from, const cold_chain::Message& message) {
    if (break_next_send_) {
        break_next_send_ = false;
        return false;
    }
    const std::uint32_t airtime = cold_chain::AirtimeMicros(lora_, message.size);
    transmissions_.push_back({from, now_micros_, airtime});
    now_micros_ += airtime;
    if (listener_) {
        listener_(message);
    }
    if (!in_reach_ || Happens(loss_)) {
        return true;
    }
    cold_chain::Message copy = message;
    if (Happens(corruption_)) {
        for (auto flips = 1 + random_() % 3; flips > 0; --flips) {
            const std::size_t bit = random_() % (copy.size * 8);
            copy.bytes[bit / 8] = static_cast<std::uint8_t>(copy.bytes[bit / 8] ^ (1U << bit % 8));
        }
    }
    arrived_[from == kDevice ? kGateway : kDevice] = copy;
    return true;
}

bool SimulatedAir::Receive(Side to, cold_chain::Message& message, std::uint32_t timeout_ms) {
    if (to == kDevice && gateway_) {
        gateway_();
    }
    if (!arrived_[to].has_value()) {
        now_micros_ += std::uint64_t{timeout_ms} * 1000;
        return false;
    }
    message = *arrived_[to];
    arrived_[to].reset();
    return true;
}

std::uint64_t SimulatedAir::BusiestHour(Side side) const {
    // An hour can only be the busiest if it ends together with a transmission.
    std::uint64_t busiest = 0;
    std::uint64_t sum = 0;
    std::size_t first = 0;
    for (const Transmission& last : transmissions_) {
        if (last.from != side) {
            continue;
        }
        sum += last.airtime_micros;
        const std::uint64_t end = last.start_micros + last.airtime_micros;
        const std::uint64_t start = end > kHour ? end - kHour : 0;
        while (transmissions_[first].from != side ||
               transmissions_[first].start_micros + transmissions_[first].airtime_micros <= start) {
            if (transmissions_[first].from == side) {
                sum -= transmissions_[first].airtime_micros;
            }
            ++first;
        }
        // Only the part of the first one that falls inside the hour.
        const std::uint64_t before =
            start > transmissions_[first].start_micros ? start - transmissions_[first].start_micros
                                                       : 0;
        busiest = std::max(busiest, sum - before);
    }
    return busiest;
}

std::uint64_t SimulatedAir::LastHour(Side side) const {
    std::uint64_t sum = 0;
    for (auto it = transmissions_.rbegin(); it != transmissions_.rend(); ++it) {
        if (it->start_micros + kHour < now_micros_) {
            break;
        }
        sum += it->from == side ? it->airtime_micros : 0;
    }
    return sum;
}
