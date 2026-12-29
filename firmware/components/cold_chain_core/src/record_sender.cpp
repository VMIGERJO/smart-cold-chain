#include "cold_chain/record_sender.hpp"

namespace cold_chain {

void RecordSender::SetTrip(const Trip& trip, const Digest& hash) {
    trip_ = trip;
    trip_tag_ = TagOf(hash);
    confirmed_ = log_.Begin();
    gateway_known_ = false;
}

SendStatus RecordSender::Run() {
    if (!seal_.HasKey()) {
        return SendStatus::kNoKey;
    }
    while (true) {
        Message message;
        if (gateway_known_) {
            RecordsMessage records;
            if (Collect(records) != LogStatus::kOk) {
                return SendStatus::kLogError;
            }
            if (records.count == 0) {
                return SendStatus::kUpToDate;
            }
            message = Encode(records);
        } else {
            // Short, so that an hour without a gateway costs little airtime.
            message = Encode(Question{trip_, trip_tag_});
        }

        const bool sent_records = gateway_known_;
        const std::uint32_t before = confirmed_.next_sequence;
        const SendStatus status = Exchange(message);
        if (status == SendStatus::kNoAirtime) {
            return status;
        }
        gateway_known_ = status == SendStatus::kUpToDate;
        if (!gateway_known_) {
            return status;
        }
        if (sent_records && confirmed_.next_sequence == before) {
            // The gateway answers but does not save. Trying again at once would only cost airtime.
            return SendStatus::kNoAnswer;
        }
    }
}

SendStatus RecordSender::Exchange(const Message& message) {
    if (!duty_cycle_.Take(AirtimeMicros(lora_, message.size + kSealedSize), clock_.NowMicros())) {
        return SendStatus::kNoAirtime;
    }
    Message sealed;
    if (!seal_.Seal(message, sealed)) {
        return SendStatus::kSealError;
    }
    if (!radio_.Send(sealed)) {
        return SendStatus::kRadioError;
    }
    // The answer takes this long to arrive. The rest is time for the gateway to store the records.
    constexpr std::uint32_t kGatewayMs = 300;
    constexpr std::uint32_t kMicrosPerMs = 1000;
    const std::uint32_t answer_ms =
        AirtimeMicros(lora_, Encode(Confirmation{}).size + kSealedAnswerSize) / kMicrosPerMs + 1;
    Message sealed_answer;
    Message answer;
    Confirmation confirmation;
    if (!radio_.Receive(sealed_answer, answer_ms + kGatewayMs) ||
        !seal_.Open(sealed_answer, answer) || !Decode(answer, confirmation)) {
        return SendStatus::kNoAnswer;
    }
    if (confirmation.unix_seconds != 0) {
        told_time_ = confirmation.unix_seconds;
    }
    return Follow(confirmation);
}

SendStatus RecordSender::Follow(const Confirmation& confirmation) {
    if (confirmation.expected > log_.NextSequence()) {
        return SendStatus::kDisagrees;
    }
    // Only backwards if the gateway lost records that it had confirmed.
    LogCursor cursor =
        confirmation.expected < confirmed_.next_sequence ? log_.Begin() : confirmed_;
    while (cursor.next_sequence < confirmation.expected) {
        LogCursor next = cursor;
        LinkedRecord linked;
        bool found = false;
        if (log_.ReadNext(next, linked, found) != LogStatus::kOk) {
            return SendStatus::kLogError;
        }
        if (!found || linked.record.sequence >= confirmation.expected) {
            // The gateway's last record is damaged here, so there is nothing to compare it with.
            cursor.next_sequence = confirmation.expected;
            confirmed_ = cursor;
            return SendStatus::kUpToDate;
        }
        cursor = next;
    }
    if (TagOf(cursor.last_hash) != confirmation.last_tag) {
        return SendStatus::kDisagrees;
    }
    confirmed_ = cursor;
    return SendStatus::kUpToDate;
}

LogStatus RecordSender::Collect(RecordsMessage& out) {
    out.expected = confirmed_.next_sequence;
    LogCursor cursor = confirmed_;
    while (out.count < kRecordsPerMessage) {
        LogCursor next = cursor;
        LinkedRecord linked;
        bool found = false;
        const LogStatus status = log_.ReadNext(next, linked, found);
        if (status != LogStatus::kOk) {
            return status;
        }
        // After a damaged record a new message starts, which tells the gateway what is missing.
        if (!found || (out.count > 0 && linked.previous != cursor.last_hash)) {
            break;
        }
        if (out.count == 0) {
            out.previous = linked.previous;
        }
        out.records[out.count] = linked.record;
        ++out.count;
        out.last_tag = TagOf(next.last_hash);
        cursor = next;
    }
    return LogStatus::kOk;
}

}  // namespace cold_chain
