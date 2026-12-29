#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/record.hpp"

namespace cold_chain {

// The temperatures of the last two hours, one place for each minute. A forecast needs nothing else.
class History {
public:
    static constexpr std::size_t kMinutes = 121;
    static constexpr std::int16_t kNone = INT16_MIN;

    // Minutes without a call, for example while the power was off, stay empty. If the clock went
    // back or stood still, the older readings have no known age any more and are forgotten.
    void Add(std::uint32_t unix_seconds, const SensorReading& load, const SensorReading& air);
    void Clear() { count_ = 0; }

    // How many minutes back it goes, empty ones included.
    std::size_t Size() const { return count_; }

    // Hundredths of a degree Celsius, or kNone. Age 0 is the newest minute.
    std::int16_t Load(std::size_t age) const { return At(load_, age); }
    std::int16_t Air(std::size_t age) const { return At(air_, age); }

private:
    using Ring = std::array<std::int16_t, kMinutes>;

    std::int16_t At(const Ring& ring, std::size_t age) const {
        return age < count_ ? ring[(newest_ + kMinutes - age) % kMinutes] : kNone;
    }
    void Push(std::int16_t load, std::int16_t air);

    Ring load_{};
    Ring air_{};
    std::size_t newest_ = 0;
    std::size_t count_ = 0;
    std::uint32_t minute_ = 0;
};

}  // namespace cold_chain
