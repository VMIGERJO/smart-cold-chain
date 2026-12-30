#include "cold_chain/radio_message.hpp"

#include <algorithm>

#include "device_kit/byte_order.hpp"
#include "device_kit/sealed_message.hpp"

namespace cold_chain {
namespace {

// The first byte.
constexpr std::uint8_t kQuestion = 1;
constexpr std::uint8_t kRecords = 2;
constexpr std::uint8_t kRecordsAfterGap = 3;
constexpr std::uint8_t kConfirmation = 4;

// A question is the kind, the trip without the bytes that are always zero, and the tag.
constexpr std::size_t kTripOffset = 1;
constexpr std::size_t kSentTripSize = 26;
constexpr std::size_t kTripTagOffset = kTripOffset + kSentTripSize;
constexpr std::size_t kQuestionSize = kTripTagOffset + 8;

constexpr std::size_t kExpectedOffset = 1;
constexpr std::size_t kTagOffset = 5;
constexpr std::size_t kTimeOffset = 13;
constexpr std::size_t kConfirmationSize = 17;

constexpr std::size_t kRecordsOffset = 13;
// Only after a gap, between the tag and the records.
constexpr std::size_t kFirstOffset = 13;
constexpr std::size_t kPreviousOffset = 17;
constexpr std::size_t kRecordsAfterGapOffset = 49;

// One record takes 15 bytes, because the device and the sequence number are known.
constexpr std::size_t kLoadOffset = 4;
constexpr std::size_t kAirOffset = 6;
constexpr std::size_t kLoadCalibrationOffset = 8;
constexpr std::size_t kAirCalibrationOffset = 10;
constexpr std::size_t kStatusOffset = 12;
constexpr std::size_t kAlarmOffset = 13;
constexpr std::size_t kBatteryOffset = 14;
constexpr std::size_t kPackedSize = 15;

// The status byte: three bits for each probe, one for the clock, and one for a record that was
// stored in the layout before the lid and the battery.
constexpr unsigned kAirShift = 3;
constexpr unsigned kStatusMask = 0x07;
constexpr unsigned kClockWasSet = 0x40;
constexpr unsigned kVersion3 = 0x80;

// The alarm byte: four bits for the alarm, two for the lid and one for the battery.
constexpr unsigned kAlarmMask = 0x0F;
constexpr unsigned kLidShift = 4;
constexpr unsigned kLidMask = 0x03;
constexpr unsigned kBatteryIsLow = 0x40;
constexpr unsigned kUnusedBit = 0x80;

static_assert(kRecordsAfterGapOffset + kRecordsPerMessage * kPackedSize + kSealedSize <=
              kMaxMessageSize);

Message Start(std::uint8_t kind, std::size_t size) {
    Message message;
    message.size = size;
    message.bytes[0] = kind;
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

void PutRecord(Message& message, std::size_t offset, const Record& record) {
    const Reading& reading = record.reading;
    auto& bytes = message.bytes;
    PutNumber(bytes, offset, reading.unix_seconds);
    PutNumber(bytes, offset + kLoadOffset, static_cast<std::uint16_t>(reading.load.centi_celsius));
    PutNumber(bytes, offset + kAirOffset, static_cast<std::uint16_t>(reading.air.centi_celsius));
    PutNumber(bytes, offset + kLoadCalibrationOffset, reading.load.calibration);
    PutNumber(bytes, offset + kAirCalibrationOffset, reading.air.calibration);
    bytes[offset + kStatusOffset] =
        static_cast<std::uint8_t>(static_cast<unsigned>(reading.load.status) |
                                  static_cast<unsigned>(reading.air.status) << kAirShift |
                                  (reading.clock_was_set ? kClockWasSet : 0U) |
                                  (record.version < kRecordVersion ? kVersion3 : 0U));
    bytes[offset + kAlarmOffset] =
        static_cast<std::uint8_t>(static_cast<unsigned>(reading.alarm) |
                                  static_cast<unsigned>(reading.lid) << kLidShift |
                                  (reading.battery_is_low ? kBatteryIsLow : 0U));
    bytes[offset + kBatteryOffset] = reading.battery;
}

bool GetRecord(const Message& message, std::size_t offset, Record& record) {
    Reading& reading = record.reading;
    const auto& bytes = message.bytes;
    const unsigned status = bytes[offset + kStatusOffset];
    const unsigned load_status = status & kStatusMask;
    const unsigned air_status = (status >> kAirShift) & kStatusMask;
    constexpr auto kLastStatus = static_cast<unsigned>(SensorStatus::kNotMeasured);
    const unsigned signals = bytes[offset + kAlarmOffset];
    const unsigned alarm = signals & kAlarmMask;
    const unsigned lid = (signals >> kLidShift) & kLidMask;
    if (load_status > kLastStatus || air_status > kLastStatus ||
        alarm > static_cast<unsigned>(Alarm::kNoReading) ||
        lid > static_cast<unsigned>(Lid::kOpened) || (signals & kUnusedBit) != 0) {
        return false;
    }
    record.version = (status & kVersion3) != 0 ? std::uint8_t{3} : kRecordVersion;
    reading.unix_seconds = GetNumber<std::uint32_t>(bytes, offset);
    reading.clock_was_set = (status & kClockWasSet) != 0;
    reading.alarm = static_cast<Alarm>(alarm);
    reading.lid = static_cast<Lid>(lid);
    reading.battery = bytes[offset + kBatteryOffset];
    reading.battery_is_low = (signals & kBatteryIsLow) != 0;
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
    Message message = Start(kQuestion, kQuestionSize);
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
    Message message = Start(kConfirmation, kConfirmationSize);
    PutNumber(message.bytes, kExpectedOffset, confirmation.expected);
    PutBytes(message, kTagOffset, confirmation.last_tag);
    PutNumber(message.bytes, kTimeOffset, confirmation.unix_seconds);
    return message;
}

bool Decode(const Message& message, Confirmation& out) {
    if (!Is(message, kConfirmation, kConfirmationSize)) {
        return false;
    }
    out.expected = GetNumber<std::uint32_t>(message.bytes, kExpectedOffset);
    GetBytes(message, kTagOffset, out.last_tag);
    out.unix_seconds = GetNumber<std::uint32_t>(message.bytes, kTimeOffset);
    return true;
}

Message Encode(const RecordsMessage& records) {
    const std::uint32_t first = records.records[0].sequence;
    const bool gap = first != records.expected;
    const std::size_t start = gap ? kRecordsAfterGapOffset : kRecordsOffset;
    Message message = Start(gap ? kRecordsAfterGap : kRecords, start + records.count * kPackedSize);
    PutNumber(message.bytes, kExpectedOffset, records.expected);
    PutBytes(message, kTagOffset, records.last_tag);
    if (gap) {
        PutNumber(message.bytes, kFirstOffset, first);
        PutBytes(message, kPreviousOffset, records.previous);
    }
    for (std::size_t i = 0; i < records.count; ++i) {
        PutRecord(message, start + i * kPackedSize, records.records[i]);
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
        record.reading.device_id = 0;
        if (!GetRecord(message, start + i * kPackedSize, record)) {
            return false;
        }
    }
    return true;
}

}  // namespace cold_chain
