#include "cold_chain/record_receiver.hpp"

namespace cold_chain {

bool FindDevice(Radio& radio, Sha256 sha256, std::uint32_t timeout_ms, std::uint64_t& device_id) {
    Message message;
    Question question;
    Digest hash{};
    if (!radio.Receive(message, timeout_ms) || !Decode(message, question) ||
        !HashTrip(question.trip, sha256, hash) || TagOf(hash) != question.trip_tag) {
        return false;
    }
    device_id = question.trip.device_id;
    return true;
}

bool RecordReceiver::Listen(std::uint32_t timeout_ms) {
    Message message;
    Confirmation confirmation;
    if (!radio_.Receive(message, timeout_ms) || !Handle(message, confirmation)) {
        return false;
    }
    confirmation.device_id = device_id_;
    confirmation.expected = position_.next_sequence;
    confirmation.last_tag = TagOf(position_.last_hash);
    const Message answer = Encode(confirmation);
    // Without airtime the device gets no answer. It then asks again later.
    if (duty_cycle_.Take(AirtimeMicros(lora_, answer.size), clock_.NowMicros())) {
        radio_.Send(answer);
    }
    return true;
}

bool RecordReceiver::Handle(const Message& message, Confirmation& answer) {
    Question question;
    if (Decode(message, question)) {
        if (question.trip.device_id != device_id_ || !OpenTrip(question)) {
            return false;
        }
        // Only here, because a device asks a question after every start.
        answer.unix_seconds = records_.UnixSeconds();
        return true;
    }
    RecordsMessage records;
    if (!open_ || !Decode(message, records) || records.device_id != device_id_) {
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
    position_ = position;
    return open_;
}

bool RecordReceiver::SaveAll(const RecordsMessage& message) {
    const bool gap = message.records[0].sequence != message.expected;
    const Digest before = gap ? message.previous : position_.last_hash;

    // First everything is checked, and only then is anything saved.
    std::array<RecordBytes, kRecordsPerMessage> encoded;
    std::array<Digest, kRecordsPerMessage> previous;
    Digest last = before;
    for (std::size_t i = 0; i < message.count; ++i) {
        previous[i] = last;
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
