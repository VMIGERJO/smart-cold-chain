#include "cold_chain/trip_keeper.hpp"

#include <algorithm>

namespace cold_chain {
namespace {

// Bytes 0-31 are the trip, but the marker in byte 0 also tells how far the start came. Bytes 32-63
// are the hash of bytes 0-31.
constexpr std::uint8_t kStarting = 0x7C;  // as in EncodeTrip
constexpr std::uint8_t kStarted = 0x7D;

}  // namespace

TripStatus TripKeeper::Find(Newest& out) {
    for (std::size_t slot = 0; slot < 2 * kSlotsPerSector; ++slot) {
        Slot bytes{};
        if (!flash_.Read(slot * kSlotSize, bytes.data(), bytes.size())) {
            return TripStatus::kFlashError;
        }
        if (std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t b) { return b == 0xFF; })) {
            continue;
        }
        const std::size_t sector = slot / kSlotsPerSector;
        out.used[sector] = slot % kSlotsPerSector + 1;

        Digest hash{};
        if (!sha256_(bytes.data(), kTripSize, hash)) {
            return TripStatus::kHashError;
        }
        if (!std::equal(hash.begin(), hash.end(), bytes.begin() + kTripSize)) {
            continue;  // unfinished or damaged
        }
        TripBytes data{};
        std::copy_n(bytes.begin(), data.size(), data.begin());
        const bool started = data[0] == kStarted;
        data[0] = started ? kStarting : data[0];
        Trip trip;
        if (!DecodeTrip(data, trip) || trip.number < out.trip.number ||
            (trip.number == out.trip.number && out.started)) {
            continue;
        }
        out.trip = trip;
        out.started = started;
        out.sector = sector;
    }
    return TripStatus::kOk;
}

// Adds a slot after the others, and moves to the other sector if this one is full.
TripStatus TripKeeper::Write(const Trip& trip, bool started) {
    Newest newest;
    const TripStatus status = Find(newest);
    if (status != TripStatus::kOk) {
        return status;
    }
    std::size_t sector = newest.sector;
    std::size_t slot = newest.used[sector];
    if (slot == kSlotsPerSector) {
        sector = 1 - sector;
        slot = 0;
        if (!flash_.EraseSector(sector * kSectorSize)) {
            return TripStatus::kFlashError;
        }
    }

    Slot bytes{};
    const TripBytes data = EncodeTrip(trip);
    std::copy(data.begin(), data.end(), bytes.begin());
    bytes[0] = started ? kStarted : kStarting;
    Digest hash{};
    if (!sha256_(bytes.data(), kTripSize, hash)) {
        return TripStatus::kHashError;
    }
    std::copy(hash.begin(), hash.end(), bytes.begin() + kTripSize);

    const std::size_t offset = sector * kSectorSize + slot * kSlotSize;
    Slot stored{};
    const bool written = flash_.Write(offset, bytes.data(), bytes.size()) &&
                         flash_.Read(offset, stored.data(), stored.size());
    return written && stored == bytes ? TripStatus::kOk : TripStatus::kFlashError;
}

TripStatus TripKeeper::Open(const Trip& trip, bool started) {
    Digest hash{};
    if (!HashTrip(trip, sha256_, hash)) {
        return TripStatus::kHashError;
    }
    if (!started) {
        // Records of this trip mean that the start did finish, and that its slot was damaged later.
        bool has_records = false;
        if (log_.HasRecordAfter(hash, has_records) != LogStatus::kOk) {
            return TripStatus::kLogError;
        }
        if (!has_records && log_.EraseAll() != LogStatus::kOk) {
            return TripStatus::kLogError;
        }
        const TripStatus status = Write(trip, true);
        if (status != TripStatus::kOk) {
            return status;
        }
    }
    if (log_.Mount(hash) != LogStatus::kOk) {
        return TripStatus::kLogError;
    }
    trip_ = trip;
    hash_ = hash;
    return TripStatus::kOk;
}

TripStatus TripKeeper::Resume() {
    Newest newest;
    const TripStatus status = Find(newest);
    if (status != TripStatus::kOk) {
        return status;
    }
    if (newest.trip.number == 0) {
        return TripStatus::kNoTrip;
    }
    return Open(newest.trip, newest.started);
}

TripStatus TripKeeper::Start(const Trip& request) {
    Newest newest;
    TripStatus status = Find(newest);
    if (status != TripStatus::kOk) {
        return status;
    }
    Trip trip = request;
    trip.number = newest.trip.number + 1;
    if (!FindLimits(trip.profile, trip.limits)) {
        return TripStatus::kUnknownProfile;
    }
    status = Write(trip, false);
    return status == TripStatus::kOk ? Open(trip, false) : status;
}

}  // namespace cold_chain
