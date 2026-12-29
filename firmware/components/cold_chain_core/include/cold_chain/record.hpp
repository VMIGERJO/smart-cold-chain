#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cold_chain {

using Digest = std::array<std::uint8_t, 32>;

// Computes SHA-256. Returns false if the crypto library fails. The platform supplies it:
// this code never contains its own hash function.
using Sha256 = bool (*)(const std::uint8_t* data, std::size_t size, Digest& out);

// Stored in flash: add values, never renumber them.
enum class SensorStatus : std::uint8_t {
    kOk = 0,
    kMissing = 1,        // no answer from the sensor
    kOutOfRange = 2,     // outside what the sensor can measure
    kChecksumError = 3,  // the answer arrived damaged
    kNotMeasured = 4,    // the sensor answered, but without a new measurement
};

// Calibration numbers count from 1.
inline constexpr std::uint16_t kNotCalibrated = 0;

struct SensorReading {
    // Hundredths of a degree Celsius, so 4.25 °C is 425. Meaningful only when status is kOk.
    std::int16_t centi_celsius = 0;
    SensorStatus status = SensorStatus::kMissing;
    // Which stored calibration corrected this temperature.
    std::uint16_t calibration = kNotCalibrated;

    bool operator==(const SensorReading& other) const {
        return centi_celsius == other.centi_celsius && status == other.status &&
               calibration == other.calibration;
    }
};

// What the device warned about. Stored in flash: add values, never renumber them.
enum class Alarm : std::uint8_t {
    kNone = 0,
    kTooCold = 1,
    kTooWarm = 2,
    kNoReading = 3,  // the load probe keeps failing, so nobody knows the temperature
};

// What the device measured at one moment, and whether it gave an alarm (CC-06).
struct Reading {
    std::uint32_t unix_seconds = 0;
    // False: nobody told the device the time since it got power. unix_seconds then counts from
    // that moment, or on from the last stored record if there is one.
    bool clock_was_set = false;
    std::uint64_t device_id = 0;
    SensorReading load;
    SensorReading air;
    Alarm alarm = Alarm::kNone;

    bool operator==(const Reading& other) const {
        return unix_seconds == other.unix_seconds && clock_was_set == other.clock_was_set &&
               device_id == other.device_id && load == other.load && air == other.air &&
               alarm == other.alarm;
    }
};

struct Record {
    std::uint32_t sequence = 0;
    Reading reading;
};

// 64 bytes: 32 of data and 32 of hash. A multiple of 32, because encrypted ESP32-S3 flash is
// written in blocks of 32 bytes.
inline constexpr std::size_t kRecordSize = 64;
inline constexpr std::size_t kHashOffset = 32;
using RecordBytes = std::array<std::uint8_t, kRecordSize>;

// The hash covers the previous record's hash and this record's data, so changing one stored
// record breaks the link to the next.
bool EncodeRecord(const Record& record, const Digest& previous, Sha256 sha256, RecordBytes& out);

// The hash as stored, without checking it.
Digest StoredHash(const RecordBytes& bytes);

bool ComputeHash(const RecordBytes& bytes, const Digest& previous, Sha256 sha256, Digest& out);

// Returns false if the bytes are not a record of a version this code knows. Does not check the hash.
bool DecodeRecord(const RecordBytes& bytes, Record& out);

}  // namespace cold_chain
