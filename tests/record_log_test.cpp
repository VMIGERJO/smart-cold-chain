#include "cold_chain/record_log.hpp"

#include <gtest/gtest.h>

#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

bool FailingSha256(const std::uint8_t*, std::size_t, Digest&) { return false; }

class RecordLogTest : public ::testing::Test {
protected:
    void AppendReadings(std::uint32_t first, std::uint32_t count) {
        for (std::uint32_t n = first; n < first + count; ++n) {
            ASSERT_EQ(log.Append(MakeReading(n)), LogStatus::kOk);
        }
    }

    SimulatedFlash flash{2 * kSectorSize, 1};
    RecordLog log{flash, HostSha256};
};

TEST_F(RecordLogTest, RefusesUseBeforeMount) {
    Collector collector;
    EXPECT_EQ(log.Append(MakeReading(0)), LogStatus::kNotMounted);
    EXPECT_EQ(log.ForEach(collector), LogStatus::kNotMounted);
}

TEST_F(RecordLogTest, CC05_RecordsSurviveARestart) {
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    AppendReadings(0, 70);  // crosses into the second sector

    RecordLog restarted(flash, HostSha256);
    ASSERT_EQ(restarted.Mount(), LogStatus::kOk);
    Collector collector;
    ASSERT_EQ(restarted.ForEach(collector), LogStatus::kOk);
    ASSERT_EQ(collector.records.size(), 70U);
    for (std::uint32_t n = 0; n < 70; ++n) {
        EXPECT_EQ(collector.records[n].sequence, n);
        EXPECT_EQ(collector.records[n].reading, MakeReading(n));
    }
}

TEST_F(RecordLogTest, CC05_FullLogRefusesAndKeepsOldRecords) {
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    AppendReadings(0, 128);
    EXPECT_EQ(log.FreeSlots(), 0U);
    EXPECT_EQ(log.Append(MakeReading(128)), LogStatus::kFull);

    RecordLog restarted(flash, HostSha256);
    ASSERT_EQ(restarted.Mount(), LogStatus::kOk);
    EXPECT_EQ(restarted.Summary().records, 128U);
    EXPECT_EQ(restarted.Append(MakeReading(128)), LogStatus::kFull);
}

// Every single bit of a stored record, not a sample.
TEST_F(RecordLogTest, CC05_AnyChangedBitIsReportedAndOtherRecordsStay) {
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    AppendReadings(0, 5);
    for (std::size_t bit = 0; bit < kRecordSize * 8; ++bit) {
        const std::size_t offset = 2 * kRecordSize + bit / 8;
        flash.FlipBit(offset, bit % 8);

        RecordLog restarted(flash, HostSha256);
        ASSERT_EQ(restarted.Mount(), LogStatus::kOk);
        Collector collector;
        ASSERT_EQ(restarted.ForEach(collector), LogStatus::kOk);
        const LogSummary summary = restarted.Summary();
        EXPECT_GE(summary.damaged_slots, 1U) << "bit " << bit;
        EXPECT_EQ(summary.torn_slots, 0U) << "bit " << bit;
        // Damage to the hash itself also hides the next record, which can no longer be checked.
        const bool hash_damaged = bit / 8 >= kHashOffset;
        ASSERT_EQ(collector.records.size(), hash_damaged ? 3U : 4U) << "bit " << bit;
        EXPECT_EQ(collector.records[1].sequence, 1U);
        EXPECT_EQ(collector.records.back().sequence, 4U);
        EXPECT_EQ(collector.records.back().reading, MakeReading(4));

        flash.FlipBit(offset, bit % 8);
    }
}

TEST_F(RecordLogTest, CC05_ReportsAWriteThatDidNotStick) {
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    AppendReadings(0, 1);
    flash.CorruptNextWrite();
    EXPECT_EQ(log.Append(MakeReading(1)), LogStatus::kNotVerified);
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    EXPECT_EQ(log.Append(MakeReading(1)), LogStatus::kOk);

    RecordLog restarted(flash, HostSha256);
    ASSERT_EQ(restarted.Mount(), LogStatus::kOk);
    EXPECT_EQ(restarted.Summary().records, 2U);
    EXPECT_EQ(restarted.Summary().torn_slots, 1U);
    EXPECT_EQ(restarted.Summary().damaged_slots, 0U);
    EXPECT_EQ(flash.IllegalWrites(), 0U);
}

// The write succeeded and only the check after it failed. The record is in flash, so the next one
// must be linked to it, or the next one is lost.
TEST_F(RecordLogTest, CC05_FailedCheckAfterAWriteLosesNothing) {
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    AppendReadings(0, 1);
    flash.FailNextRead();
    EXPECT_EQ(log.Append(MakeReading(1)), LogStatus::kFlashError);
    if (log.Append(MakeReading(2)) == LogStatus::kNotMounted) {
        ASSERT_EQ(log.Mount(), LogStatus::kOk);
        ASSERT_EQ(log.Append(MakeReading(2)), LogStatus::kOk);
    }

    RecordLog restarted(flash, HostSha256);
    ASSERT_EQ(restarted.Mount(), LogStatus::kOk);
    Collector collector;
    ASSERT_EQ(restarted.ForEach(collector), LogStatus::kOk);
    ASSERT_EQ(collector.records.size(), 3U);
    EXPECT_EQ(collector.records[2].reading, MakeReading(2));
}

// A failed read or hash must not look like an empty or damaged log.
TEST_F(RecordLogTest, HardwareErrorsStopTheMount) {
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    AppendReadings(0, 1);
    flash.FailNextRead();
    RecordLog unreadable(flash, HostSha256);
    EXPECT_EQ(unreadable.Mount(), LogStatus::kFlashError);
    EXPECT_EQ(unreadable.Append(MakeReading(1)), LogStatus::kNotMounted);
    RecordLog unhashable(flash, FailingSha256);
    EXPECT_EQ(unhashable.Mount(), LogStatus::kHashError);
}

TEST_F(RecordLogTest, EraseAllStartsAnEmptyLog) {
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    AppendReadings(0, 70);
    ASSERT_EQ(log.EraseAll(), LogStatus::kOk);
    EXPECT_EQ(log.Summary().records, 0U);
    AppendReadings(500, 1);
    Collector collector;
    ASSERT_EQ(log.ForEach(collector), LogStatus::kOk);
    ASSERT_EQ(collector.records.size(), 1U);
    EXPECT_EQ(collector.records[0].sequence, 0U);
}

}  // namespace
