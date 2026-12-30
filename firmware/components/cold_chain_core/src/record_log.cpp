#include "cold_chain/record_log.hpp"

namespace cold_chain {
namespace {

// Decodes the slots on their way to someone else, and remembers the last number.
class Decoder : public SlotSink {
public:
    explicit Decoder(RecordSink* sink) : sink_(sink) {}

    void OnSlot(const SlotBytes& slot) override {
        Record record;
        if (!DecodeRecord(slot, record)) {
            return;
        }
        next_sequence_ = record.sequence + 1;
        if (sink_ != nullptr) {
            sink_->OnRecord(record);
        }
    }
    std::uint32_t NextSequence() const { return next_sequence_; }

private:
    RecordSink* sink_;
    std::uint32_t next_sequence_ = 0;
};

}  // namespace

bool RecordLog::IsRecord(const SlotBytes& slot) {
    Record record;
    return DecodeRecord(slot, record);
}

LogStatus RecordLog::Mount(const Digest& start) {
    Decoder decoder(nullptr);
    const LogStatus status = log_.Mount(start, &decoder);
    if (status == LogStatus::kOk) {
        next_sequence_ = decoder.NextSequence();
    }
    return status;
}

LogStatus RecordLog::ForEach(RecordSink& sink) {
    Decoder decoder(&sink);
    return log_.ForEach(decoder);
}

LogStatus RecordLog::ReadNext(LogCursor& cursor, LinkedRecord& out, bool& found) {
    HashLog::Cursor place{cursor.next_slot, cursor.last_hash};
    SlotBytes slot{};
    const LogStatus status = log_.ReadNext(place, slot, out.previous, found);
    if (found) {
        DecodeRecord(slot, out.record);
        cursor = {place.next_slot, out.record.sequence + 1, place.last_hash};
    }
    return status;
}

LogStatus RecordLog::Append(const Reading& reading) {
    RecordBytes bytes{};
    EncodeRecordData({next_sequence_, reading}, bytes);  // only fails for an older layout
    const LogStatus status = log_.Append(bytes);
    if (status == LogStatus::kOk) {
        ++next_sequence_;
    }
    return status;
}

LogStatus RecordLog::EraseAll() {
    const LogStatus status = log_.EraseAll();
    if (status == LogStatus::kOk) {
        next_sequence_ = 0;
    }
    return status;
}

}  // namespace cold_chain
