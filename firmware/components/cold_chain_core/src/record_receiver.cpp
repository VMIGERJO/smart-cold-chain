#include "cold_chain/record_receiver.hpp"

namespace cold_chain {

bool RecordReceiver::Listen(std::uint32_t timeout_ms) {
    Message sealed;
    Message message;
    Confirmation confirmation;
    if (!radio_.Receive(sealed, timeout_ms) || !seal_.Open(sealed, message) ||
        !Handle(message, confirmation)) {
        return false;
    }
    confirmation.expected = position_.next_sequence;
    confirmation.last_tag = TagOf(position_.last_hash);
    const Message answer = Encode(confirmation);
    // Without airtime the device gets no answer. It then asks again later.
    if (duty_cycle_.Take(AirtimeMicros(lora_, answer.size + kSealedAnswerSize),
                         clock_.NowMicros()) &&
        seal_.Seal(answer, sealed)) {
        radio_.Send(sealed);
    }
    return true;
}

bool RecordReceiver::Handle(const Message& message, Confirmation& answer) {
    Question question;
    if (Decode(message, question)) {
        if (!OpenTrip(question) || !seal_.Remember()) {
            return false;
        }
        // Only here, because a device asks a question after every start.
        answer.unix_seconds = records_.UnixSeconds();
        return true;
    }
    RecordsMessage records;
    if (!open_ || !Decode(message, records)) {
        return false;
    }
    // For another position, the answer tells the device where to continue.
    return records.expected != position_.next_sequence || SaveAll(records);
}

bool RecordReceiver::OpenTrip(const Question& question) {
    Digest hash{};
    if (!HashTrip(question.trip, sha256_, hash) || TagOf(hash) != question.trip_tag) {
        return false;
    }
    if (open_ && hash == trip_hash_) {
        return true;
    }
    ReceivedUpTo position{0, hash};
    open_ = records_.Open(question.trip, hash, position);
    trip_hash_ = hash;
    device_id_ = question.trip.device_id;
    position_ = position;
    return open_;
}

bool RecordReceiver::SaveAll(RecordsMessage& message) {
    const bool gap = message.records[0].sequence != message.expected;
    const Digest before = gap ? message.previous : position_.last_hash;

    // First everything is checked, and only then is anything saved.
    std::array<RecordBytes, kRecordsPerMessage> encoded;
    std::array<Digest, kRecordsPerMessage> previous;
    Digest last = before;
    for (std::size_t i = 0; i < message.count; ++i) {
        previous[i] = last;
        message.records[i].reading.device_id = device_id_;
        if (!EncodeRecord(message.records[i], last, sha256_, encoded[i])) {
            return false;
        }
        last = StoredHash(encoded[i]);
    }
    if (TagOf(last) != message.last_tag) {
        return false;
    }
    for (std::size_t i = 0; i < message.count; ++i) {
        const Record& record = message.records[i];
        if (!records_.Save(encoded[i], previous[i])) {
            break;
        }
        position_ = {record.sequence + 1, StoredHash(encoded[i])};
    }
    return true;
}

}  // namespace cold_chain
