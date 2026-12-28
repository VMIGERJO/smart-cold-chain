#pragma once

#include <cstddef>
#include <cstdint>

#include "cold_chain/flash_device.hpp"
#include "cold_chain/record.hpp"

namespace cold_chain {

enum class LogStatus {
    kOk,
    kNotMounted,
    kFull,
    kFlashError,
    kHashError,
    kNotVerified,  // the record did not read back as written
};

struct LogSummary {
    std::uint32_t records = 0;
    std::uint32_t torn_slots = 0;     // writes that never finished
    std::uint32_t damaged_slots = 0;  // stored records that changed afterwards
};

// A place in the log, just after the last record that was read from it. RecordLog::Begin gives the
// one before the oldest record.
struct LogCursor {
    std::size_t next_slot = 0;
    std::uint32_t next_sequence = 0;
    Digest last_hash{};
};

// A record with the hash it was linked to. That is the hash of the record before it, or of a
// damaged slot.
struct LinkedRecord {
    Record record;
    Digest previous{};
};

class RecordSink {
public:
    RecordSink() = default;
    virtual ~RecordSink() = default;
    RecordSink(const RecordSink&) = delete;
    RecordSink& operator=(const RecordSink&) = delete;

    virtual void OnRecord(const Record& record) = 0;
};

// An append-only log of temperature records in flash (CC-05, CC-06).
//
// Once Append returns kOk, a power cut cannot lose or change that record. A full log refuses new
// records and never overwrites old ones; only EraseAll removes them.
class RecordLog {
public:
    // `flash` must outlive the log.
    RecordLog(FlashDevice& flash, Sha256 sha256) : flash_(flash), sha256_(sha256) {}

    // Finds the end of the log. Call after every start, before anything else. `start` is what the
    // first record is linked to: the hash of the trip.
    LogStatus Mount(const Digest& start = {});

    // Whether the log holds a record that is linked to `start`. Works without Mount.
    LogStatus HasRecordAfter(const Digest& start, bool& found);

    // After kFlashError or kNotVerified, call Mount before appending again. The reading may or may
    // not have been stored; appending it a second time is safe.
    LogStatus Append(const Reading& reading);

    // Passes every intact record to `sink`, oldest first.
    LogStatus ForEach(RecordSink& sink);

    LogCursor Begin() const { return {0, 0, start_}; }

    // Reads the next intact record after `cursor` and moves the cursor past it. Leaves `found` false
    // and the cursor where it was if there is none yet. A cursor stays valid until EraseAll.
    LogStatus ReadNext(LogCursor& cursor, LinkedRecord& out, bool& found);

    // Removes all records. After a power cut during this call, the oldest records may remain.
    LogStatus EraseAll();

    LogSummary Summary() const { return state_.summary; }
    std::size_t CapacitySlots() const { return flash_.Size() / kRecordSize; }
    std::size_t FreeSlots() const { return CapacitySlots() - state_.next_slot; }
    std::uint32_t NextSequence() const { return state_.next_sequence; }

private:
    struct State {
        std::size_t next_slot = 0;
        std::uint32_t next_sequence = 0;
        Digest last_hash{};
        LogSummary summary;
    };

    LogStatus Scan(State& state, RecordSink* sink);

    FlashDevice& flash_;
    Sha256 sha256_;
    Digest start_{};
    State state_;
    bool mounted_ = false;
};

}  // namespace cold_chain
