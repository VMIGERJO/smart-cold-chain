#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/flash_device.hpp"
#include "cold_chain/record_log.hpp"
#include "cold_chain/trip.hpp"

namespace cold_chain {

enum class TripStatus {
    kOk,
    kNoTrip,          // nothing was ever started, so nothing can be recorded
    kUnknownProfile,
    kFlashError,
    kHashError,
    kLogError,
};

// Remembers the current trip in flash, and starts new ones.
//
// Starting a trip erases the record log, which takes several steps. If the power fails halfway,
// Resume finishes the job, so a log never holds records of two trips. The trips have a flash area
// of their own, of two sectors that take turns: one is erased only when the other holds the newest
// trip.
class TripKeeper {
public:
    // The references must outlive the keeper. `flash` has two sectors.
    TripKeeper(FlashDevice& flash, RecordLog& log, Sha256 sha256)
        : flash_(flash), log_(log), sha256_(sha256) {}

    // Finds the current trip and mounts the log for it. Call after every start, before anything
    // else.
    TripStatus Resume();

    // Erases the log and starts the next trip. The number and the limits in `request` are filled
    // in here. The caller first checks whether every record of the last trip was sent.
    TripStatus Start(const Trip& request);

    // Only after Resume or Start returned kOk.
    const Trip& Current() const { return trip_; }
    const Digest& Hash() const { return hash_; }

private:
    static constexpr std::size_t kSlotSize = 64;
    static constexpr std::size_t kSlotsPerSector = kSectorSize / kSlotSize;
    using Slot = std::array<std::uint8_t, kSlotSize>;

    struct Newest {
        Trip trip;               // number 0 if there is none
        bool started = false;    // the log was erased for this trip
        std::size_t sector = 0;  // that holds it
        std::array<std::size_t, 2> used{};  // slots of each sector that are not free
    };

    TripStatus Find(Newest& out);
    TripStatus Write(const Trip& trip, bool started);
    TripStatus Open(const Trip& trip, bool started);

    FlashDevice& flash_;
    RecordLog& log_;
    Sha256 sha256_;
    Trip trip_;
    Digest hash_{};
};

}  // namespace cold_chain
