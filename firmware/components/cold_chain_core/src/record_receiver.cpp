#include "cold_chain/record_receiver.hpp"

namespace cold_chain {

bool RecordReceiver::Listen(std::uint32_t timeout_ms) {
    Message message;
    if (!radio_.Receive(message, timeout_ms) || !Handle(message)) {
        return false;
    }
    const Message answer =
        Encode(Confirmation{device_id_, position_.next_sequence, TagOf(position_.last_hash)});
    // Without airtime the device gets no answer. It then asks again later.
    if (duty_cycle_.Take(AirtimeMicros(lora_, answer.size), clock_.NowMicros())) {
        radio_.Send(answer);
    }
    return true;
}

bool RecordReceiver::Handle(const Message& message) {
    Question question;
    if (Decode(message, question)) {
        return question.device_id == device_id_;
    }
    RecordsMessage records;
    if (!Decode(message, records) || records.device_id != device_id_) {
        return false;
    }
    // For another position, the answer tells the device where to continue.
    return records.expected != position_.next_sequence || SaveAll(records);
}

bool RecordReceiver::SaveAll(const RecordsMessage& message) {
    const bool gap = message.records[0].sequence != message.expected;
    const Digest before = gap ? message.previous : position_.last_hash;

    // First everything is checked, and only then is anything saved.
    std::array<RecordBytes, kRecordsPerMessage> encoded;
    Digest last = before;
    for (std::size_t i = 0; i < message.count; ++i) {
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
        if (!records_.Save(record, encoded[i])) {
            break;
        }
        position_ = {record.sequence + 1, StoredHash(encoded[i])};
    }
    return true;
}

}  // namespace cold_chain
