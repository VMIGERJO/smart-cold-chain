// Cold chain M1: the log survives power cuts (CC-05), here on simulated flash.
#include <random>

#include <gtest/gtest.h>

#include "cold_chain/record_log.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

// Restarts after a cut and checks the promise: every confirmed reading is there, unchanged and in
// order. The reading being written may be there too, but only whole. Adds it to `confirmed` if so.
void CheckAfterRestart(SimulatedFlash& flash, std::vector<Reading>& confirmed,
                       const Reading& in_progress) {
    flash.RestorePower();
    RecordLog log(flash, HostSha256);
    ASSERT_EQ(log.Mount(), LogStatus::kOk);
    Collector collector;
    ASSERT_EQ(log.ForEach(collector), LogStatus::kOk);

    if (collector.records.size() == confirmed.size() + 1) {
        confirmed.push_back(in_progress);
    }
    ASSERT_EQ(collector.records.size(), confirmed.size());
    for (std::size_t i = 0; i < confirmed.size(); ++i) {
        ASSERT_EQ(collector.records[i].sequence, i);
        ASSERT_EQ(collector.records[i].reading, confirmed[i]);
    }
    ASSERT_EQ(log.Summary().damaged_slots, 0U);
    ASSERT_EQ(flash.IllegalWrites(), 0U);
}

class RandomPowerCuts : public ::testing::TestWithParam<std::uint32_t> {};

TEST_P(RandomPowerCuts, CC05_HundredCutsLoseNothing) {
    std::mt19937 random(GetParam());
    SimulatedFlash flash(64 * kSectorSize, GetParam());
    std::vector<Reading> confirmed;
    std::uint32_t n = 0;

    for (int cut = 0; cut < 100; ++cut) {
        RecordLog log(flash, HostSha256);
        ASSERT_EQ(log.Mount(), LogStatus::kOk);
        // Within the next 20 records, at any byte.
        flash.CutPowerAfter(random() % (20 * kRecordSize));
        Reading reading;
        bool power_failed = false;
        while (!power_failed) {
            reading = MakeReading(n++);
            try {
                ASSERT_EQ(log.Append(reading), LogStatus::kOk);
                confirmed.push_back(reading);
            } catch (const PowerCut&) {
                power_failed = true;
            }
        }
        ASSERT_NO_FATAL_FAILURE(CheckAfterRestart(flash, confirmed, reading)) << "cut " << cut;
    }
    EXPECT_GT(confirmed.size(), 500U);
}

INSTANTIATE_TEST_SUITE_P(Seeds, RandomPowerCuts, ::testing::Range(1U, 21U));

// Not random: a cut at each byte of one write, with 20 different half-written results each.
TEST(PowerCut, CC05_CutAtEveryByteOfAWrite) {
    for (std::size_t byte = 0; byte <= kRecordSize; ++byte) {
        for (std::uint32_t seed = 0; seed < 20; ++seed) {
            SimulatedFlash flash(kSectorSize, seed);
            std::vector<Reading> confirmed;
            RecordLog log(flash, HostSha256);
            ASSERT_EQ(log.Mount(), LogStatus::kOk);
            for (std::uint32_t n = 0; n < 3; ++n) {
                ASSERT_EQ(log.Append(MakeReading(n)), LogStatus::kOk);
                confirmed.push_back(MakeReading(n));
            }
            flash.CutPowerAfter(byte);
            ASSERT_THROW(log.Append(MakeReading(3)), PowerCut);
            ASSERT_NO_FATAL_FAILURE(CheckAfterRestart(flash, confirmed, MakeReading(3)))
                << "byte " << byte << " seed " << seed;

            // The log must still work afterwards.
            RecordLog restarted(flash, HostSha256);
            ASSERT_EQ(restarted.Mount(), LogStatus::kOk);
            ASSERT_EQ(restarted.Append(MakeReading(9)), LogStatus::kOk);
            confirmed.push_back(MakeReading(9));
            ASSERT_NO_FATAL_FAILURE(CheckAfterRestart(flash, confirmed, MakeReading(9)));
        }
    }
}

// Erasing removes the newest records first, so a cut leaves the oldest ones, still in order.
TEST(PowerCut, CC05_CutWhileErasingLeavesAUsableLog) {
    constexpr std::size_t kSectors = 4;
    for (std::size_t sectors_done = 0; sectors_done < kSectors; ++sectors_done) {
        SimulatedFlash flash(kSectors * kSectorSize, 7);
        RecordLog log(flash, HostSha256);
        ASSERT_EQ(log.Mount(), LogStatus::kOk);
        for (std::uint32_t n = 0; n < 200; ++n) {
            ASSERT_EQ(log.Append(MakeReading(n)), LogStatus::kOk);
        }
        flash.CutPowerAfter(sectors_done);
        ASSERT_THROW(log.EraseAll(), PowerCut);
        flash.RestorePower();

        RecordLog restarted(flash, HostSha256);
        ASSERT_EQ(restarted.Mount(), LogStatus::kOk);
        Collector collector;
        ASSERT_EQ(restarted.ForEach(collector), LogStatus::kOk);
        for (std::size_t i = 0; i < collector.records.size(); ++i) {
            ASSERT_EQ(collector.records[i].reading, MakeReading(static_cast<std::uint32_t>(i)));
        }
        EXPECT_GE(collector.records.size(), (kSectors - 1 - sectors_done) * 64);

        ASSERT_EQ(restarted.EraseAll(), LogStatus::kOk);
        ASSERT_EQ(restarted.Append(MakeReading(0)), LogStatus::kOk);
        EXPECT_EQ(restarted.Summary().records, 1U);
        EXPECT_EQ(flash.IllegalWrites(), 0U);
    }
}

}  // namespace
