#include "cold_chain/radio_message.hpp"

#include <algorithm>

#include "byte_order.hpp"

namespace cold_chain {
namespace {

// The first byte: version 2 of these messages in the high half, the kind in the low half.
constexpr std::uint8_t kQuestion = 0x21;
constexpr std::uint8_t kRecords = 0x22;
constexpr std::uint8_t kRecordsAfterGap = 0x23;
constexpr std::uint8_t kConfirmation = 0x25;  // 0x24 was one without the time

// Every message starts with its kind, and all but the question continue with the device.
constexpr std::size_t kDeviceOffset = 1;

// A question is the kind, the trip without the bytes that are always zero, and the tag.
constexpr std::size_t kTripOffset = 1;
constexpr std::size_t kSentTripSize = 26;
constexpr std::size_t kTripTagOffset = kTripOffset + kSentTripSize;
constexpr std::size_t kQuestionSize = kTripTagOffset + 8;

constexpr std::size_t kExpectedOffset = 9;
constexpr std::size_t kTagOffset = 13;
constexpr std::size_t kTimeOffset = 21;
constexpr std::size_t kConfirmationSize = 25;

constexpr std::size_t kRecordsOffset = 21;
// Only after a gap, between the tag and the records.
constexpr std::size_t kFirstOffset = 21;
constexpr std::size_t kPreviousOffset = 25;
constexpr std::size_t kRecordsAfterGapOffset = 57;

// One record takes 14 bytes, because the device and the sequence number are known.
constexpr std::size_t kLoadOffset = 4;
constexpr std::size_t kAirOffset = 6;
constexpr std::size_t kLoadCalibrationOffset = 8;
constexpr std::size_t kAirCalibrationOffset = 10;
constexpr std::size_t kStatusOffset = 12;
constexpr std::size_t kAlarmOffset = 13;
constexpr std::size_t kPackedSize = 14;

// The status byte: three bits for each probe, then one for the clock.
constexpr unsigned kAirShift = 3;
constexpr unsigned kStatusMask = 0x07;
constexpr unsigned kClockWasSet = 0x40;
constexpr unsigned kUnusedBits = 0x80;

static_assert(kRecordsAfterGapOffset + kRecordsPerMessage * kPackedSize <= kMaxMessageSize);

Message Start(std::uint8_t kind, std::uint64_t device_id, std::size_t size) {
    Message message;
    message.size = size;
    message.bytes[0] = kind;
    PutNumber(message.bytes, kDeviceOffset, device_id);
    return message;
}

bool Is(const Message& message, std::uint8_t kind, std::size_t size) {
    return message.size == size && message.bytes[0] == kind;
}

template <std::size_t Size>
void PutBytes(Message& message, std::size_t offset, const std::array<std::uint8_t, Size>& bytes) {
    std::copy(bytes.begin(), bytes.end(), message.bytes.begin() + offset);
}

template <std::size_t Size>
void GetBytes(const Message& message, std::size_t offset, std::array<std::uint8_t, Size>& bytes) {
    std::copy_n(message.bytes.begin() + offset, Size, bytes.begin());
}

void PutReading(Message& message, std::size_t offset, const Reading& reading) {
    auto& bytes = message.bytes;
    PutNumber(bytes, offset, reading.unix_seconds);
    PutNumber(bytes, offset + kLoadOffset, static_cast<std::uint16_t>(reading.load.centi_celsius));
    PutNumber(bytes, offset + kAirOffset, static_cast<std::uint16_t>(reading.air.centi_celsius));
    PutNumber(bytes, offset + kLoadCalibrationOffset, reading.load.calibration);
    PutNumber(bytes, offset + kAirCalibrationOffset, reading.air.calibration);
    bytes[offset + kStatusOffset] =
        static_cast<std::uint8_t>(static_cast<unsigned>(reading.load.status) |
                                  static_cast<unsigned>(reading.air.status) << kAirShift |
                                  (reading.clock_was_set ? kClockWasSet : 0U));
    bytes[offset + kAlarmOffset] = static_cast<std::uint8_t>(reading.alarm);
}

bool GetReading(const Message& message, std::size_t offset, Reading& reading) {
    const auto& bytes = message.bytes;
    const unsigned status = bytes[offset + kStatusOffset];
    const unsigned load_status = status & kStatusMask;
    const unsigned air_status = (status >> kAirShift) & kStatusMask;
    constexpr auto kLastStatus = static_cast<unsigned>(SensorStatus::kNotMeasured);
    const std::uint8_t alarm = bytes[offset + kAlarmOffset];
    if ((status & kUnusedBits) != 0 || load_status > kLastStatus || air_status > kLastStatus ||
        alarm > static_cast<std::uint8_t>(Alarm::kNoReading)) {
        return false;
    }
    reading.unix_seconds = GetNumber<std::uint32_t>(bytes, offset);
    reading.clock_was_set = (status & kClockWasSet) != 0;
    reading.alarm = static_cast<Alarm>(alarm);
    reading.load = {
        static_cast<std::int16_t>(GetNumber<std::uint16_t>(bytes, offset + kLoadOffset)),
        static_cast<SensorStatus>(load_status),
        GetNumber<std::uint16_t>(bytes, offset + kLoadCalibrationOffset)};
    reading.air = {
        static_cast<std::int16_t>(GetNumber<std::uint16_t>(bytes, offset + kAirOffset)),
        static_cast<SensorStatus>(air_status),
        GetNumber<std::uint16_t>(bytes, offset + kAirCalibrationOffset)};
    return true;
}

}  // namespace

HashTag TagOf(const Digest& hash) {
    HashTag tag{};
    std::copy_n(hash.begin(), tag.size(), tag.begin());
    return tag;
}

Message Encode(const Question& question) {
    Message message;
    message.size = kQuestionSize;
    message.bytes[0] = kQuestion;
    const TripBytes trip = EncodeTrip(question.trip);
    std::copy_n(trip.begin(), kSentTripSize, message.bytes.begin() + kTripOffset);
    PutBytes(message, kTripTagOffset, question.trip_tag);
    return message;
}

bool Decode(const Message& message, Question& out) {
    if (!Is(message, kQuestion, kQuestionSize)) {
        return false;
    }
    TripBytes trip{};
    std::copy_n(message.bytes.begin() + kTripOffset, kSentTripSize, trip.begin());
    GetBytes(message, kTripTagOffset, out.trip_tag);
    return DecodeTrip(trip, out.trip);
}

Message Encode(const Confirmation& confirmation) {
    Message message = Start(kConfirmation, confirmation.device_id, kConfirmationSize);
    PutNumber(message.bytes, kExpectedOffset, confirmation.expected);
    PutBytes(message, kTagOffset, confirmation.last_tag);
    PutNumber(message.bytes, kTimeOffset, confirmation.unix_seconds);
    return message;
}

bool Decode(const Message& message, Confirmation& out) {
    if (!Is(message, kConfirmation, kConfirmationSize)) {
        return false;
    }
    out.device_id = GetNumber<std::uint64_t>(message.bytes, kDeviceOffset);
    out.expected = GetNumber<std::uint32_t>(message.bytes, kExpectedOffset);
    GetBytes(message, kTagOffset, out.last_tag);
    out.unix_seconds = GetNumber<std::uint32_t>(message.bytes, kTimeOffset);
    return true;
}

Message Encode(const RecordsMessage& records) {
    const std::uint32_t first = records.records[0].sequence;
    const bool gap = first != records.expected;
    const std::size_t start = gap ? kRecordsAfterGapOffset : kRecordsOffset;
    Message message = Start(gap ? kRecordsAfterGap : kRecords, records.device_id,
                            start + records.count * kPackedSize);
    PutNumber(message.bytes, kExpectedOffset, records.expected);
    PutBytes(message, kTagOffset, records.last_tag);
    if (gap) {
        PutNumber(message.bytes, kFirstOffset, first);
        PutBytes(message, kPreviousOffset, records.previous);
    }
    for (std::size_t i = 0; i < records.count; ++i) {
        PutReading(message, start + i * kPackedSize, records.records[i].reading);
    }
    return message;
}

bool Decode(const Message& message, RecordsMessage& out) {
    const bool gap = message.bytes[0] == kRecordsAfterGap;
    const std::size_t start = gap ? kRecordsAfterGapOffset : kRecordsOffset;
    if ((!gap && message.bytes[0] != kRecords) || message.size <= start ||
        message.size > message.bytes.size() || (message.size - start) % kPackedSize != 0) {
        return false;
    }
    out.count = (message.size - start) / kPackedSize;
    if (out.count > kRecordsPerMessage) {
        return false;
    }
    out.device_id = GetNumber<std::uint64_t>(message.bytes, kDeviceOffset);
    out.expected = GetNumber<std::uint32_t>(message.bytes, kExpectedOffset);
    GetBytes(message, kTagOffset, out.last_tag);
    out.previous = Digest{};
    std::uint32_t first = out.expected;
    if (gap) {
        first = GetNumber<std::uint32_t>(message.bytes, kFirstOffset);
        GetBytes(message, kPreviousOffset, out.previous);
        if (first <= out.expected) {
            return false;
        }
    }
    for (std::size_t i = 0; i < out.count; ++i) {
        Record& record = out.records[i];
        record.sequence = first + static_cast<std::uint32_t>(i);
        record.reading.device_id = out.device_id;
        if (!GetReading(message, start + i * kPackedSize, record.reading)) {
            return false;
        }
    }
    return true;
}

}  // namespace cold_chain
