#include "cold_chain/duty_cycle.hpp"

#include <algorithm>

namespace cold_chain {
namespace {

constexpr std::uint64_t kUnitsPerMicro = 4000;
constexpr std::uint64_t kMicrosPerHour = 3'600'000'000;

}  // namespace

void DutyCycle::Update(std::uint64_t now_micros) {
    // An hour fills the savings from empty, so more than that makes no difference.
    const std::uint64_t elapsed =
        now_micros > updated_ ? std::min(now_micros - updated_, kMicrosPerHour) : 0;
    const std::uint64_t most = kMicrosPerHour * permille_;
    saved_ = std::min(most, saved_ + 3 * elapsed * permille_);
    updated_ = now_micros;
}

bool DutyCycle::Take(std::uint32_t airtime_micros, std::uint64_t now_micros) {
    Update(now_micros);
    const std::uint64_t cost = airtime_micros * kUnitsPerMicro;
    if (cost > saved_) {
        return false;
    }
    saved_ -= cost;
    return true;
}

std::uint32_t DutyCycle::SavedMicros(std::uint64_t now_micros) {
    Update(now_micros);
    return static_cast<std::uint32_t>(saved_ / kUnitsPerMicro);
}

}  // namespace cold_chain
