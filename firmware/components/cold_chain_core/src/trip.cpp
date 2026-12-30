#include "cold_chain/trip.hpp"

#include "device_kit/byte_order.hpp"

namespace cold_chain {
namespace {

constexpr std::size_t kMarkerOffset = 0;
constexpr std::size_t kVersionOffset = 1;
constexpr std::size_t kFlagsOffset = 2;
constexpr std::size_t kProfileOffset = 3;
constexpr std::size_t kNumberOffset = 4;
constexpr std::size_t kTimeOffset = 8;
constexpr std::size_t kDeviceOffset = 12;
constexpr std::size_t kLowOffset = 20;
constexpr std::size_t kHighOffset = 22;
constexpr std::size_t kIntervalOffset = 24;

constexpr std::uint8_t kMarker = 0x7C;
constexpr std::uint8_t kVersion = 1;
constexpr unsigned kClockWasSet = 0x01;
constexpr unsigned kSimulated = 0x02;

}  // namespace

TripBytes EncodeTrip(const Trip& trip) {
    TripBytes bytes{};
    bytes[kMarkerOffset] = kMarker;
    bytes[kVersionOffset] = kVersion;
    bytes[kFlagsOffset] = static_cast<std::uint8_t>((trip.clock_was_set ? kClockWasSet : 0U) |
                                                    (trip.simulated ? kSimulated : 0U));
    bytes[kProfileOffset] = static_cast<std::uint8_t>(trip.profile);
    PutNumber(bytes, kNumberOffset, trip.number);
    PutNumber(bytes, kTimeOffset, trip.unix_seconds);
    PutNumber(bytes, kDeviceOffset, trip.device_id);
    PutNumber(bytes, kLowOffset, static_cast<std::uint16_t>(trip.limits.low));
    PutNumber(bytes, kHighOffset, static_cast<std::uint16_t>(trip.limits.high));
    PutNumber(bytes, kIntervalOffset, trip.interval_seconds);
    return bytes;
}

bool DecodeTrip(const TripBytes& bytes, Trip& out) {
    Limits usual;
    const auto profile = static_cast<Profile>(bytes[kProfileOffset]);
    if (bytes[kMarkerOffset] != kMarker || bytes[kVersionOffset] != kVersion ||
        !FindLimits(profile, usual)) {
        return false;
    }
    out.profile = profile;
    out.clock_was_set = (bytes[kFlagsOffset] & kClockWasSet) != 0;
    out.simulated = (bytes[kFlagsOffset] & kSimulated) != 0;
    out.number = GetNumber<std::uint32_t>(bytes, kNumberOffset);
    out.unix_seconds = GetNumber<std::uint32_t>(bytes, kTimeOffset);
    out.device_id = GetNumber<std::uint64_t>(bytes, kDeviceOffset);
    out.limits = {static_cast<std::int16_t>(GetNumber<std::uint16_t>(bytes, kLowOffset)),
                  static_cast<std::int16_t>(GetNumber<std::uint16_t>(bytes, kHighOffset))};
    out.interval_seconds = GetNumber<std::uint16_t>(bytes, kIntervalOffset);
    return true;
}

bool HashTrip(const Trip& trip, Sha256 sha256, Digest& out) {
    const TripBytes bytes = EncodeTrip(trip);
    return sha256(bytes.data(), bytes.size(), out);
}

}  // namespace cold_chain
