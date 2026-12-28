#include "cold_chain/record_log.hpp"

#include <algorithm>

namespace cold_chain {
namespace {

bool IsBlank(const RecordBytes& bytes) {
    return std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t b) { return b == 0xFF; });
}

}  // namespace

LogStatus RecordLog::Mount(const Digest& start) {
    mounted_ = false;
    start_ = start;
    State state;
    const LogStatus status = Scan(state, nullptr);
    if (status == LogStatus::kOk) {
        state_ = state;
        mounted_ = true;
    }
    return status;
}

LogStatus RecordLog::ForEach(RecordSink& sink) {
    if (!mounted_) {
        return LogStatus::kNotMounted;
    }
    State ignored;
    return Scan(ignored, &sink);
}

// Walks through all slots and decides for each whether it holds an intact record.
//
// A record is intact when its hash follows from the previous record's hash. A slot that fails
// this check is undecided until the next intact record shows which record that one was linked to:
//  - to the last intact record: the undecided slots were never confirmed writes, so torn;
//  - to the slot just before it: that slot once held a confirmed record, so it was damaged.
// Undecided slots at the end count as torn. A last record that was damaged after it was stored
// looks the same, and this scan cannot tell the two apart.
LogStatus RecordLog::Scan(State& state, RecordSink* sink) {
    std::uint32_t undecided = 0;
    std::uint32_t blanks = 0;
    state.last_hash = start_;
    Digest slot_before = start_;

    for (std::size_t slot = 0; slot < CapacitySlots(); ++slot) {
        RecordBytes bytes{};
        if (!flash_.Read(slot * kRecordSize, bytes.data(), bytes.size())) {
            return LogStatus::kFlashError;
        }
        if (IsBlank(bytes)) {
            ++blanks;
            continue;
        }
        undecided += blanks;  // blank slots with something after them are not free space
        blanks = 0;
        state.next_slot = slot + 1;

        const Digest stored = StoredHash(bytes);
        Digest after_last_intact{};
        Digest after_slot_before{};
        if (!ComputeHash(bytes, state.last_hash, sha256_, after_last_intact) ||
            !ComputeHash(bytes, slot_before, sha256_, after_slot_before)) {
            return LogStatus::kHashError;
        }
        slot_before = stored;

        const bool follows_last_intact = stored == after_last_intact;
        const bool follows_slot_before = stored == after_slot_before;
        Record record;
        if ((!follows_last_intact && !follows_slot_before) || !DecodeRecord(bytes, record)) {
            ++undecided;
            continue;
        }
        if (follows_last_intact) {
            state.summary.torn_slots += undecided;
        } else {
            state.summary.damaged_slots += undecided;
        }
        undecided = 0;
        ++state.summary.records;
        state.last_hash = stored;
        state.next_sequence = record.sequence + 1;
        if (sink != nullptr) {
            sink->OnRecord(record);
        }
    }
    state.summary.torn_slots += undecided;
    return LogStatus::kOk;
}

LogStatus RecordLog::HasRecordAfter(const Digest& start, bool& found) {
    found = false;
    for (std::size_t slot = 0; slot < CapacitySlots() && !found; ++slot) {
        RecordBytes bytes{};
        if (!flash_.Read(slot * kRecordSize, bytes.data(), bytes.size())) {
            return LogStatus::kFlashError;
        }
        Digest hash{};
        if (IsBlank(bytes)) {
            continue;
        }
        if (!ComputeHash(bytes, start, sha256_, hash)) {
            return LogStatus::kHashError;
        }
        found = hash == StoredHash(bytes);
    }
    return LogStatus::kOk;
}

LogStatus RecordLog::ReadNext(LogCursor& cursor, LinkedRecord& out, bool& found) {
    found = false;
    if (!mounted_) {
        return LogStatus::kNotMounted;
    }
    Digest slot_before = cursor.last_hash;
    for (std::size_t slot = cursor.next_slot; slot < state_.next_slot; ++slot) {
        RecordBytes bytes{};
        if (!flash_.Read(slot * kRecordSize, bytes.data(), bytes.size())) {
            return LogStatus::kFlashError;
        }
        if (IsBlank(bytes)) {
            continue;
        }
        const Digest stored = StoredHash(bytes);
        // The same rule as in Scan.
        for (const Digest& previous : {cursor.last_hash, slot_before}) {
            Digest hash{};
            if (!ComputeHash(bytes, previous, sha256_, hash)) {
                return LogStatus::kHashError;
            }
            if (hash == stored && DecodeRecord(bytes, out.record)) {
                out.previous = previous;
                cursor = {slot + 1, out.record.sequence + 1, stored};
                found = true;
                return LogStatus::kOk;
            }
        }
        slot_before = stored;
    }
    return LogStatus::kOk;
}

LogStatus RecordLog::Append(const Reading& reading) {
    if (!mounted_) {
        return LogStatus::kNotMounted;
    }
    if (FreeSlots() == 0) {
        return LogStatus::kFull;
    }
    RecordBytes bytes{};
    if (!EncodeRecord({state_.next_sequence, reading}, state_.last_hash, sha256_, bytes)) {
        return LogStatus::kHashError;
    }

    const std::size_t offset = state_.next_slot * kRecordSize;
    RecordBytes stored{};
    const bool written = flash_.Write(offset, bytes.data(), bytes.size());
    const bool read_back = written && flash_.Read(offset, stored.data(), stored.size());
    if (!read_back || stored != bytes) {
        // The slot may hold nothing, half a record or a whole one. Only a new scan can tell.
        mounted_ = false;
        return read_back ? LogStatus::kNotVerified : LogStatus::kFlashError;
    }

    ++state_.next_slot;
    state_.last_hash = StoredHash(bytes);
    ++state_.next_sequence;
    ++state_.summary.records;
    return LogStatus::kOk;
}

LogStatus RecordLog::EraseAll() {
    mounted_ = false;
    // Last sector first, so that a power cut leaves the start of the log intact.
    for (std::size_t end = flash_.Size(); end > 0; end -= kSectorSize) {
        if (!flash_.EraseSector(end - kSectorSize)) {
            return LogStatus::kFlashError;
        }
    }
    state_ = State{};
    state_.last_hash = start_;
    mounted_ = true;
    return LogStatus::kOk;
}

}  // namespace cold_chain
