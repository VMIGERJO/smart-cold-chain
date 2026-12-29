#include "cold_chain/radio_message.hpp"

#include <gtest/gtest.h>

#include "test_support.hpp"

using namespace cold_chain;

namespace {

RecordsMessage MakeRecords(std::uint32_t expected, std::uint32_t first, std::size_t count) {
    RecordsMessage records;
    records.expected = expected;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint32_t sequence = first + static_cast<std::uint32_t>(i);
        records.records[i] = {sequence, MakeReading(sequence)};
        records.records[i].reading.device_id = 0;  // the message leaves it out
    }
    records.count = count;
    records.last_tag = {1, 2, 3, 4, 5, 6, 7, 8};
    return records;
}

void ExpectSame(const RecordsMessage& a, const RecordsMessage& b) {
    EXPECT_EQ(a.expected, b.expected);
    EXPECT_EQ(a.last_tag, b.last_tag);
    ASSERT_EQ(a.count, b.count);
    for (std::size_t i = 0; i < a.count; ++i) {
        EXPECT_EQ(a.records[i].sequence, b.records[i].sequence);
        EXPECT_EQ(a.records[i].reading, b.records[i].reading);
        EXPECT_EQ(a.records[i].version, b.records[i].version);
    }
}

TEST(RadioMessage, CC06_RecordsArriveAsTheyWere) {
    for (std::size_t count = 1; count <= kRecordsPerMessage; ++count) {
        RecordsMessage sent = MakeRecords(70'000, 70'000, count);
        sent.records[0].reading.load = {-1000, SensorStatus::kOk, 65535};
        sent.records[0].reading.air = {0, SensorStatus::kNotMeasured, 3};
        sent.records[0].reading.clock_was_set = false;
        sent.records[0].reading.alarm = Alarm::kNoReading;
        sent.records[0].reading.lid = Lid::kUnknown;
        sent.records[0].reading.battery = 255;
        sent.records[0].reading.battery_is_low = true;
        sent.records[0].version = 3;
        const Message message = Encode(sent);
        EXPECT_EQ(message.size, 13 + 15 * count);
        RecordsMessage received;
        ASSERT_TRUE(Decode(message, received));
        ExpectSame(sent, received);
    }
}

TEST(RadioMessage, CC05_AGapTravelsWithTheHashBeforeIt) {
    RecordsMessage sent = MakeRecords(7, 9, 10);
    sent.previous.fill(0xAB);
    RecordsMessage received;
    ASSERT_TRUE(Decode(Encode(sent), received));
    ExpectSame(sent, received);
    EXPECT_EQ(received.previous, sent.previous);
}

TEST(RadioMessage, QuestionAndConfirmationArriveAsTheyWere) {
    Question question;
    Trip trip = MakeTrip(Profile::kPlatelets);
    trip.number = 0x01020304;
    trip.limits = {-150, 2400};
    trip.interval_seconds = 300;
    const Message message = Encode(Question{trip, {1, 2, 3}});
    EXPECT_EQ(message.size, 35U);
    ASSERT_TRUE(Decode(message, question));
    EXPECT_EQ(question.trip, trip);
    EXPECT_EQ(question.trip_tag, (HashTag{1, 2, 3}));

    Confirmation confirmation;
    ASSERT_TRUE(Decode(Encode(Confirmation{99, {9, 8, 7}, 1'900'000'001}), confirmation));
    EXPECT_EQ(confirmation.expected, 99U);
    EXPECT_EQ(confirmation.last_tag, (HashTag{9, 8, 7}));
    EXPECT_EQ(confirmation.unix_seconds, 1'900'000'001U);
}

TEST(RadioMessage, RefusesEveryOtherLengthAndKind) {
    const Message whole = Encode(MakeRecords(5, 5, 3));
    for (std::size_t size = 0; size <= kMaxMessageSize; ++size) {
        Message message = whole;
        message.size = size;
        RecordsMessage records;
        const bool fits = size > 13 && (size - 13) % 15 == 0 && size <= 163;
        EXPECT_EQ(Decode(message, records), fits) << size;
    }
    Question question;
    Confirmation confirmation;
    RecordsMessage records;
    EXPECT_FALSE(Decode(whole, question));
    EXPECT_FALSE(Decode(whole, confirmation));
    EXPECT_FALSE(Decode(Encode(Question{MakeTrip(), {}}), confirmation));
    EXPECT_FALSE(Decode(Encode(Confirmation{}), question));
    EXPECT_FALSE(Decode(Encode(Confirmation{}), records));
}

TEST(RadioMessage, RefusesAStatusThatDoesNotExist) {
    for (const std::uint8_t status : std::array<std::uint8_t, 2>{0x05, 0x28}) {
        Message message = Encode(MakeRecords(5, 5, 1));
        message.bytes[message.size - 3] = status;
        RecordsMessage records;
        EXPECT_FALSE(Decode(message, records)) << int{status};
    }
}

TEST(RadioMessage, RefusesAnAlarmOrALidThatDoesNotExist) {
    for (const std::uint8_t signals : std::array<std::uint8_t, 3>{0x04, 0x30, 0x80}) {
        Message message = Encode(MakeRecords(5, 5, 1));
        message.bytes[message.size - 2] = signals;
        RecordsMessage records;
        EXPECT_FALSE(Decode(message, records)) << int{signals};
    }
}

TEST(RadioMessage, RefusesAGapThatGoesBack) {
    RecordsMessage records;
    EXPECT_FALSE(Decode(Encode(MakeRecords(9, 7, 1)), records));
}

}  // namespace
