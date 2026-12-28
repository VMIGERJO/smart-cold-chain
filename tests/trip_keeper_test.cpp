// Cold chain M4: starting a trip never mixes records, and never loses the trip that was started
// (CC-05). On simulated flash.
#include "cold_chain/trip_keeper.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <random>

#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

// A device with a small log. Restart forgets everything but the flash.
class Device {
public:
    explicit Device(std::uint32_t seed = 1)
        : records(3 * kSectorSize, seed), trips(2 * kSectorSize, seed + 1) {
        Restart();
    }

    void Restart() {
        records.RestorePower();
        trips.RestorePower();
        log.emplace(records, HostSha256);
        keeper.emplace(trips, *log, HostSha256);
    }
    void Append(std::uint32_t first, std::uint32_t count) {
        for (std::uint32_t n = first; n < first + count; ++n) {
            ASSERT_EQ(log->Append(MakeReading(n)), LogStatus::kOk);
        }
    }
    std::vector<Record> Records() {
        Collector collector;
        EXPECT_EQ(log->ForEach(collector), LogStatus::kOk);
        return collector.records;
    }

    SimulatedFlash records;
    SimulatedFlash trips;
    std::optional<RecordLog> log;
    std::optional<TripKeeper> keeper;
};

TEST(TripKeeper, ADeviceStartsWithoutATrip) {
    Device device;
    EXPECT_EQ(device.keeper->Resume(), TripStatus::kNoTrip);
    EXPECT_EQ(device.log->Append(MakeReading(0)), LogStatus::kNotMounted);
}

TEST(TripKeeper, CC05_TheTripAndItsRecordsSurviveARestart) {
    Device device;
    ASSERT_EQ(device.keeper->Start(MakeTrip(Profile::kPlatelets)), TripStatus::kOk);
    device.Append(0, 100);
    device.Restart();
    ASSERT_EQ(device.keeper->Resume(), TripStatus::kOk);
    Trip expected = MakeTrip(Profile::kPlatelets);
    expected.number = 1;
    expected.limits = {2000, 2400};
    EXPECT_EQ(device.keeper->Current(), expected);
    EXPECT_EQ(device.Records().size(), 100U);
    EXPECT_EQ(device.log->Summary().damaged_slots, 0U);
}

TEST(TripKeeper, CC05_TheFirstRecordIsLinkedToTheTrip) {
    Device device;
    ASSERT_EQ(device.keeper->Start(MakeTrip()), TripStatus::kOk);
    device.Append(0, 1);
    LogCursor cursor = device.log->Begin();
    LinkedRecord first;
    bool found = false;
    ASSERT_EQ(device.log->ReadNext(cursor, first, found), LogStatus::kOk);
    ASSERT_TRUE(found);
    EXPECT_EQ(first.previous, device.keeper->Hash());
    EXPECT_NE(first.previous, Digest{});
}

TEST(TripKeeper, RefusesAnUnknownProfileAndKeepsTheOldTrip) {
    Device device;
    ASSERT_EQ(device.keeper->Start(MakeTrip()), TripStatus::kOk);
    device.Append(0, 3);
    EXPECT_EQ(device.keeper->Start(MakeTrip(static_cast<Profile>(9))),
              TripStatus::kUnknownProfile);
    EXPECT_EQ(device.keeper->Current().number, 1U);
    EXPECT_EQ(device.Records().size(), 3U);
}

// The two sectors have to take turns several times.
TEST(TripKeeper, CC05_CountsThroughManyTrips) {
    Device device;
    for (std::uint32_t number = 1; number <= 500; ++number) {
        ASSERT_EQ(device.keeper->Start(MakeTrip()), TripStatus::kOk);
        ASSERT_EQ(device.keeper->Current().number, number);
        EXPECT_EQ(device.log->Summary().records, 0U);
        device.Append(number, 2);
        device.Restart();
        ASSERT_EQ(device.keeper->Resume(), TripStatus::kOk);
        ASSERT_EQ(device.keeper->Current().number, number);
        ASSERT_EQ(device.Records().size(), 2U);
    }
    EXPECT_EQ(device.trips.IllegalWrites(), 0U);
}

class CutWhileStarting : public ::testing::TestWithParam<std::uint32_t> {};

// The power fails at every possible step of a start. Afterwards the device is on the old trip with
// all its records, or on the new one with none.
TEST_P(CutWhileStarting, CC05_TheLogBelongsToOneTrip) {
    // From fresh sectors to one that is full, so that the other must be erased.
    for (std::uint32_t earlier = 1; earlier <= 40; ++earlier) {
        std::mt19937 random(GetParam() * 1000 + earlier);
        Device device(static_cast<std::uint32_t>(random()));
        for (std::uint32_t i = 0; i < earlier; ++i) {
            ASSERT_EQ(device.keeper->Start(MakeTrip()), TripStatus::kOk);
        }
        device.Append(0, 150);
        // Writing a trip takes 64 steps, twice. Erasing the log takes 3, in its own flash.
        const bool in_log = random() % 4 == 0;
        const std::uint32_t steps = static_cast<std::uint32_t>(random() % (in_log ? 3 : 130));
        (in_log ? device.records : device.trips).CutPowerAfter(steps);
        bool cut = false;
        try {
            EXPECT_EQ(device.keeper->Start(MakeTrip()), TripStatus::kOk);
        } catch (const PowerCut&) {
            cut = true;
        }
        // Sometimes it fails again while the device is finishing the job.
        device.Restart();
        if (random() % 2 == 0) {
            (random() % 2 == 0 ? device.records : device.trips).CutPowerAfter(random() % 64);
            try {
                EXPECT_EQ(device.keeper->Resume(), TripStatus::kOk);
            } catch (const PowerCut&) {
            }
            device.Restart();
        }
        ASSERT_EQ(device.keeper->Resume(), TripStatus::kOk);
        const std::uint32_t number = device.keeper->Current().number;
        const std::size_t records = device.Records().size();
        EXPECT_EQ(device.log->Summary().damaged_slots, 0U);
        if (number == earlier) {
            EXPECT_TRUE(cut);
            EXPECT_EQ(records, 150U);
        } else {
            ASSERT_EQ(number, earlier + 1);
            EXPECT_EQ(records, 0U);
        }
        ASSERT_EQ(device.log->Append(MakeReading(7)), LogStatus::kOk);
        EXPECT_EQ(device.records.IllegalWrites() + device.trips.IllegalWrites(), 0U);
    }
}

INSTANTIATE_TEST_SUITE_P(Seeds, CutWhileStarting, ::testing::Range(1U, 21U));

// Damage to the note that the trip was started must not look like an unfinished start, because
// finishing one erases the log.
TEST(TripKeeper, CC05_DamageToTheTripDoesNotEraseTheRecords) {
    for (std::size_t slot = 0; slot < 2; ++slot) {
        for (std::size_t byte = 0; byte < 64; ++byte) {
            Device device;
            ASSERT_EQ(device.keeper->Start(MakeTrip()), TripStatus::kOk);
            device.Append(0, 5);
            device.trips.FlipBit(slot * 64 + byte, byte % 8);
            for (int restart = 0; restart < 2; ++restart) {
                device.Restart();
                ASSERT_EQ(device.keeper->Resume(), TripStatus::kOk);
                EXPECT_EQ(device.keeper->Current().number, 1U);
                ASSERT_EQ(device.Records().size(), 5U) << "slot " << slot << " byte " << byte;
            }
        }
    }
}

TEST(TripKeeper, HardwareErrorsAreNotTakenForAnEmptyMemory) {
    Device device;
    ASSERT_EQ(device.keeper->Start(MakeTrip()), TripStatus::kOk);
    device.Append(0, 5);
    device.trips.FailNextRead();
    EXPECT_EQ(device.keeper->Resume(), TripStatus::kFlashError);
    device.records.FailNextRead();
    EXPECT_EQ(device.keeper->Resume(), TripStatus::kLogError);
    ASSERT_EQ(device.keeper->Resume(), TripStatus::kOk);
    EXPECT_EQ(device.Records().size(), 5U);
}

}  // namespace
