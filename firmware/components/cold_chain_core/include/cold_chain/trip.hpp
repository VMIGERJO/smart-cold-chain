#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/alarm.hpp"
#include "cold_chain/record.hpp"

namespace cold_chain {

// What was agreed at the start of a trip. It never changes afterwards.
struct Trip {
    std::uint32_t number = 0;  // counts from 1 on each device
    std::uint32_t unix_seconds = 0;
    bool clock_was_set = false;  // false: unix_seconds counts from power-on instead
    bool simulated = false;      // the readings do not come from real probes
    std::uint64_t device_id = 0;
    Profile profile = Profile::kCold;
    Limits limits;
    std::uint16_t interval_seconds = 60;  // between two readings

    bool operator==(const Trip& other) const {
        return number == other.number && unix_seconds == other.unix_seconds &&
               clock_was_set == other.clock_was_set && simulated == other.simulated &&
               device_id == other.device_id && profile == other.profile &&
               limits == other.limits && interval_seconds == other.interval_seconds;
    }
};

inline constexpr std::size_t kTripSize = 32;
using TripBytes = std::array<std::uint8_t, kTripSize>;

TripBytes EncodeTrip(const Trip& trip);

// Returns false if the bytes are not a trip of a version and profile that this code knows.
bool DecodeTrip(const TripBytes& bytes, Trip& out);

// The first record of a trip is linked to this hash. All records therefore depend on the trip
// number and the limits, and records of two trips can never be mixed up.
bool HashTrip(const Trip& trip, Sha256 sha256, Digest& out);

}  // namespace cold_chain
