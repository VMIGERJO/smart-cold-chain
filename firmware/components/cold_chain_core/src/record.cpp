#include "cold_chain/record.hpp"

#include <algorithm>

#include "byte_order.hpp"

namespace cold_chain {
namespace {

// Byte layout.
constexpr std::size_t kMarkerOffset = 0;
constexpr std::size_t kVersionOffset = 1;
constexpr std::size_t kFlagsOffset = 2;
constexpr std::size_t kAlarmOffset = 3;
constexpr std::size_t kSequenceOffset = 4;
constexpr std::size_t kTimeOffset = 8;
constexpr std::size_t kDeviceOffset = 12;
constexpr std::size_t kLoadOffset = 20;
constexpr std::size_t kAirOffset = 24;
constexpr std::size_t kLoadCalibrationOffset = 28;
constexpr std::size_t kAirCalibrationOffset = 30;

constexpr std::uint8_t kMarker = 0xCC;
constexpr std::uint8_t kVersion = 3;
// Older versions differ only in bytes that were still zero: version 2 has no alarm, and version 1
// has no calibration numbers either.
constexpr std::uint8_t kFirstVersion = 1;
constexpr std::uint8_t kClockWasSet = 0x01;

void PutSensor(RecordBytes& bytes, std::size_t offset, const SensorReading& sensor) {
    PutNumber(bytes, offset, static_cast<std::uint16_t>(sensor.centi_celsius));
    bytes[offset + 2] = static_cast<std::uint8_t>(sensor.status);
}

bool GetSensor(const RecordBytes& bytes, std::size_t offset, SensorReading& sensor) {
    const std::uint8_t status = bytes[offset + 2];
    if (status > static_cast<std::uint8_t>(SensorStatus::kNotMeasured)) {
        return false;
    }
    sensor.centi_celsius = static_cast<std::int16_t>(GetNumber<std::uint16_t>(bytes, offset));
    sensor.status = static_cast<SensorStatus>(status);
    return true;
}

}  // namespace

bool EncodeRecord(const Record& record, const Digest& previous, Sha256 sha256, RecordBytes& out) {
    out.fill(0);
    out[kMarkerOffset] = kMarker;
    out[kVersionOffset] = kVersion;
    out[kFlagsOffset] = record.reading.clock_was_set ? kClockWasSet : std::uint8_t{0};
    out[kAlarmOffset] = static_cast<std::uint8_t>(record.reading.alarm);
    PutNumber(out, kSequenceOffset, record.sequence);
    PutNumber(out, kTimeOffset, record.reading.unix_seconds);
    PutNumber(out, kDeviceOffset, record.reading.device_id);
    PutSensor(out, kLoadOffset, record.reading.load);
    PutSensor(out, kAirOffset, record.reading.air);
    PutNumber(out, kLoadCalibrationOffset, record.reading.load.calibration);
    PutNumber(out, kAirCalibrationOffset, record.reading.air.calibration);

    Digest hash{};
    if (!ComputeHash(out, previous, sha256, hash)) {
        return false;
    }
    std::copy(hash.begin(), hash.end(), out.begin() + kHashOffset);
    return true;
}

Digest StoredHash(const RecordBytes& bytes) {
    Digest hash{};
    std::copy(bytes.begin() + kHashOffset, bytes.end(), hash.begin());
    return hash;
}

bool ComputeHash(const RecordBytes& bytes, const Digest& previous, Sha256 sha256, Digest& out) {
    std::array<std::uint8_t, sizeof(Digest) + kHashOffset> input{};
    const auto data = std::copy(previous.begin(), previous.end(), input.begin());
    std::copy_n(bytes.begin(), kHashOffset, data);
    return sha256(input.data(), input.size(), out);
}

bool DecodeRecord(const RecordBytes& bytes, Record& out) {
    const std::uint8_t version = bytes[kVersionOffset];
    if (bytes[kMarkerOffset] != kMarker || version < kFirstVersion ||
        version > kVersion ||
        bytes[kAlarmOffset] > static_cast<std::uint8_t>(Alarm::kNoReading)) {
        return false;
    }
    out.reading.alarm = static_cast<Alarm>(bytes[kAlarmOffset]);
    out.sequence = GetNumber<std::uint32_t>(bytes, kSequenceOffset);
    out.reading.unix_seconds = GetNumber<std::uint32_t>(bytes, kTimeOffset);
    out.reading.clock_was_set = (bytes[kFlagsOffset] & kClockWasSet) != 0;
    out.reading.device_id = GetNumber<std::uint64_t>(bytes, kDeviceOffset);
    out.reading.load.calibration = GetNumber<std::uint16_t>(bytes, kLoadCalibrationOffset);
    out.reading.air.calibration = GetNumber<std::uint16_t>(bytes, kAirCalibrationOffset);
    return GetSensor(bytes, kLoadOffset, out.reading.load) &&
           GetSensor(bytes, kAirOffset, out.reading.air);
}

}  // namespace cold_chain
