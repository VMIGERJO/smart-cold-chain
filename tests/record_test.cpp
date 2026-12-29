#include "cold_chain/record.hpp"

#include <algorithm>

#include <gtest/gtest.h>

#include "sha256_host.hpp"

using namespace cold_chain;

namespace {
Record Example() {
    Record record;
    record.sequence = 0x01020304;
    record.reading.unix_seconds = 0x6B328D06;
    record.reading.clock_was_set = true;
    record.reading.device_id = 0xDE300000000001;  // invented
    record.reading.load = {-1025, SensorStatus::kOk, 0x0203};
    record.reading.air = {0, SensorStatus::kChecksumError};
    record.reading.alarm = Alarm::kTooCold;
    record.reading.lid = Lid::kOpened;
    record.reading.battery = 195;  // 4.875 V
    record.reading.battery_is_low = true;
    return record;
}

// The same without a lid and a battery, as version 3 stored it.
Record Version3() {
    Record record = Example();
    record.version = 3;
    record.reading.lid = Lid::kUnknown;
    record.reading.battery = kBatteryNotMeasured;
    record.reading.battery_is_low = false;
    return record;
}
}  // namespace

// Known answer from FIPS 180, so the tests do not trust a wrong hash.
TEST(HostSha256, MatchesPublishedExample) {
    const std::array<std::uint8_t, 3> abc{'a', 'b', 'c'};
    Digest digest{};
    ASSERT_TRUE(HostSha256(abc.data(), abc.size(), digest));
    EXPECT_EQ(digest[0], 0xBA);
    EXPECT_EQ(digest[1], 0x78);
    EXPECT_EQ(digest[31], 0xAD);
}

TEST(Record, CC06_KeepsEveryField) {
    RecordBytes bytes{};
    ASSERT_TRUE(EncodeRecord(Example(), Digest{}, HostSha256, bytes));
    Record decoded;
    ASSERT_TRUE(DecodeRecord(bytes, decoded));
    EXPECT_EQ(decoded.sequence, Example().sequence);
    EXPECT_EQ(decoded.reading, Example().reading);
}

// Old logs must stay readable, so the layout may only change together with the version.
TEST(Record, CC06_LayoutIsFixed) {
    RecordBytes bytes{};
    ASSERT_TRUE(EncodeRecord(Example(), Digest{}, HostSha256, bytes));
    const std::array<std::uint8_t, 32> expected{
        0xCC, 0x04, 0x0D, 0x01,                          // marker, version, flags, alarm
        0x04, 0x03, 0x02, 0x01,                          // sequence, lowest byte first
        0x06, 0x8D, 0x32, 0x6B,                          // time
        0x01, 0x00, 0x00, 0x00, 0x00, 0x30, 0xDE, 0x00,  // device
        0xFF, 0xFB, 0x00, 0xC3,                          // load: -1025, ok; battery
        0x00, 0x00, 0x03, 0x00,                          // air: 0, checksum error
        0x03, 0x02, 0x00, 0x00};                         // calibration of load and of air
    EXPECT_TRUE(std::equal(expected.begin(), expected.end(), bytes.begin()));
}

// Records of the first firmware may still be in a log, on their way to the gateway.
TEST(Record, CC05_AVersion3RecordKeepsItsBytes) {
    RecordBytes bytes{};
    ASSERT_TRUE(EncodeRecord(Version3(), Digest{}, HostSha256, bytes));
    const std::array<std::uint8_t, 32> expected{
        0xCC, 0x03, 0x01, 0x01, 0x04, 0x03, 0x02, 0x01, 0x06, 0x8D, 0x32, 0x6B, 0x01, 0x00, 0x00, 0x00,
        0x00, 0x30, 0xDE, 0x00, 0xFF, 0xFB, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x03, 0x02, 0x00, 0x00};
    EXPECT_TRUE(std::equal(expected.begin(), expected.end(), bytes.begin()));
    Record decoded;
    ASSERT_TRUE(DecodeRecord(bytes, decoded));
    EXPECT_EQ(decoded.version, 3);
    EXPECT_EQ(decoded.reading, Version3().reading);
    RecordBytes again{};
    ASSERT_TRUE(EncodeRecord(decoded, Digest{}, HostSha256, again));
    EXPECT_EQ(again, bytes);
}

TEST(Record, CC06_HashDependsOnPreviousRecord) {
    RecordBytes first{};
    RecordBytes second{};
    Digest previous{};
    ASSERT_TRUE(EncodeRecord(Example(), previous, HostSha256, first));
    previous[0] = 1;
    ASSERT_TRUE(EncodeRecord(Example(), previous, HostSha256, second));
    EXPECT_NE(StoredHash(first), StoredHash(second));
}

// Version 2 had no alarm, and version 1 no calibration numbers either. Those bytes were always zero.
TEST(Record, CC05_StillReadsOlderVersions) {
    for (const std::uint8_t version : {std::uint8_t{1}, std::uint8_t{2}}) {
        Record record = Version3();
        record.reading.alarm = Alarm::kNone;
        record.reading.load.calibration = version == 1 ? std::uint16_t{0} : std::uint16_t{7};
        RecordBytes bytes{};
        ASSERT_TRUE(EncodeRecord(record, Digest{}, HostSha256, bytes));
        bytes[1] = version;
        Record decoded;
        ASSERT_TRUE(DecodeRecord(bytes, decoded));
        EXPECT_EQ(decoded.reading, record.reading);
        EXPECT_FALSE(EncodeRecord(decoded, Digest{}, HostSha256, bytes)) << "nothing writes these";
    }
}

TEST(Record, CC06_KeepsEveryStateOfTheLid) {
    RecordBytes bytes{};
    Record decoded;
    for (const Lid lid : {Lid::kUnknown, Lid::kClosed, Lid::kOpened}) {
        Record record = Example();
        record.reading.lid = lid;
        ASSERT_TRUE(EncodeRecord(record, Digest{}, HostSha256, bytes));
        ASSERT_TRUE(DecodeRecord(bytes, decoded));
        EXPECT_EQ(decoded.reading.lid, lid);
    }
    bytes[2] = 0x07;
    EXPECT_FALSE(DecodeRecord(bytes, decoded));
}

TEST(Record, RejectsUnknownVersion) {
    RecordBytes bytes{};
    ASSERT_TRUE(EncodeRecord(Example(), Digest{}, HostSha256, bytes));
    Record decoded;
    for (const std::uint8_t version : {std::uint8_t{0}, std::uint8_t{5}, std::uint8_t{255}}) {
        bytes[1] = version;
        EXPECT_FALSE(DecodeRecord(bytes, decoded));
    }
}

TEST(Record, CC06_KeepsEveryAlarmAndRejectsOthers) {
    RecordBytes bytes{};
    Record decoded;
    for (const Alarm alarm :
         {Alarm::kNone, Alarm::kTooCold, Alarm::kTooWarm, Alarm::kNoReading}) {
        Record record = Example();
        record.reading.alarm = alarm;
        ASSERT_TRUE(EncodeRecord(record, Digest{}, HostSha256, bytes));
        ASSERT_TRUE(DecodeRecord(bytes, decoded));
        EXPECT_EQ(decoded.reading.alarm, alarm);
    }
    bytes[3] = 4;
    EXPECT_FALSE(DecodeRecord(bytes, decoded));
}

TEST(Record, CC06_KeepsEverySensorStatus) {
    for (const SensorStatus status :
         {SensorStatus::kOk, SensorStatus::kMissing, SensorStatus::kOutOfRange,
          SensorStatus::kChecksumError, SensorStatus::kNotMeasured}) {
        Record record = Example();
        record.reading.load.status = status;
        RecordBytes bytes{};
        ASSERT_TRUE(EncodeRecord(record, Digest{}, HostSha256, bytes));
        Record decoded;
        ASSERT_TRUE(DecodeRecord(bytes, decoded));
        EXPECT_EQ(decoded.reading.load.status, status);
    }
}
