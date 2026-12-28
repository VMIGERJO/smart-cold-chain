#include "practice_trip.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include "practice_files.hpp"

using namespace cold_chain;

namespace {

constexpr std::uint32_t kSeed = 1;

std::string Text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

std::vector<std::vector<std::string>> Rows(const std::filesystem::path& path) {
    std::istringstream text(Text(path));
    std::vector<std::vector<std::string>> rows;
    for (std::string line; std::getline(text, line);) {
        std::istringstream fields(line);
        rows.emplace_back();
        for (std::string field; std::getline(fields, field, ',');) {
            rows.back().push_back(field);
        }
    }
    return rows;
}

class PracticeFilesTest : public testing::Test {
protected:
    static constexpr std::uint32_t kTrips = 60;

    void SetUp() override {
        folder_ = std::filesystem::path(testing::TempDir()) /
                  (std::string("cold_chain_") +
                   testing::UnitTest::GetInstance()->current_test_info()->name());
        std::filesystem::remove_all(folder_);
    }
    void TearDown() override { std::filesystem::remove_all(folder_); }

    std::filesystem::path folder_;
};

// CC-07 asks for a fair test, so no trip may be in two files, and every trip must be complete.
TEST_F(PracticeFilesTest, Cc07KeepsEveryTripWholeAndInOneSet) {
    WriteTrips(folder_, kSeed, kTrips);
    std::map<std::string, std::string> set_of;
    std::map<std::string, std::size_t> minutes;
    for (const char* set : {"train", "validation", "test", "other-boxes"}) {
        const auto rows = Rows(folder_ / ("simulated-" + std::string(set) + ".csv"));
        for (std::size_t i = 1; i < rows.size(); ++i) {
            const auto [place, added] = set_of.emplace(rows[i][0], set);
            ASSERT_EQ(place->second, set) << "trip " << rows[i][0];
            ASSERT_EQ(rows[i][1], std::to_string(++minutes[rows[i][0]]));
        }
    }
    const auto trips = Rows(folder_ / "simulated-trips.csv");
    ASSERT_EQ(trips.size(), kTrips + 1);
    ASSERT_EQ(set_of.size(), kTrips);
    for (std::size_t i = 1; i < trips.size(); ++i) {
        EXPECT_EQ(trips[i][1], set_of.at(trips[i][0]));
        EXPECT_EQ(trips[i][3], std::to_string(minutes.at(trips[i][0])));
    }
}

std::string Field(const SensorReading& reading) {
    return reading.status == SensorStatus::kOk ? std::to_string(reading.centi_celsius) : "";
}

TEST_F(PracticeFilesTest, Cc06WritesWhatTheDeviceWouldStore) {
    const auto summaries = WriteTrips(folder_, kSeed, kTrips);
    const auto trips = Rows(folder_ / "simulated-trips.csv");
    std::map<PracticeSet, SetSummary> expected;
    int failed = 0;
    for (const char* set : {"train", "validation", "test", "other-boxes"}) {
        const auto rows = Rows(folder_ / ("simulated-" + std::string(set) + ".csv"));
        for (std::size_t row = 1; row < rows.size();) {
            const auto number = static_cast<std::uint32_t>(std::stoul(rows[row][0]));
            const PracticePlan plan = MakePlan(kSeed, number);
            const auto readings = RunTrip(plan, kSeed);
            std::uint32_t lid_open = 0;
            for (std::size_t i = 0; i < readings.size(); ++i, ++row) {
                const PracticeReading& reading = readings[i];
                const std::vector<std::string> fields{
                    std::to_string(number),
                    std::to_string(i + 1),
                    Field(reading.load),
                    std::to_string(static_cast<int>(reading.load.status)),
                    Field(reading.air),
                    std::to_string(static_cast<int>(reading.air.status)),
                    std::to_string(static_cast<int>(reading.alarm))};
                ASSERT_EQ(rows[row], fields);
                failed += reading.load.status == SensorStatus::kOk ? 0 : 1;
                lid_open += plan.LidOpen(static_cast<std::uint32_t>(i + 1)) ? 1U : 0U;
            }
            const auto breach = FirstBreach(readings);
            const auto& trip = trips[number];
            EXPECT_EQ(trip[13], std::to_string(lid_open));
            EXPECT_EQ(trip.size() > 15 ? trip[15] : "", breach ? std::to_string(*breach) : "");
            SetSummary& summary = expected[SetOf(number)];
            ++summary.trips;
            summary.early += breach && *breach <= 30 ? 1U : 0U;
        }
    }
    EXPECT_GT(failed, 0);
    for (const auto& [set, summary] : expected) {
        EXPECT_EQ(summaries[static_cast<std::size_t>(set)].trips, summary.trips);
        EXPECT_EQ(summaries[static_cast<std::size_t>(set)].early, summary.early);
    }
}

TEST_F(PracticeFilesTest, WritesTheSameFilesAgainForTheSameSeed) {
    WriteTrips(folder_ / "a", kSeed, 20);
    WriteTrips(folder_ / "b", kSeed, 20);
    WriteTrips(folder_ / "c", kSeed + 1, 20);
    for (const auto& file : std::filesystem::directory_iterator(folder_ / "a")) {
        const auto name = file.path().filename();
        EXPECT_EQ(Text(file.path()), Text(folder_ / "b" / name)) << name;
        EXPECT_NE(Text(file.path()), Text(folder_ / "c" / name)) << name;
    }
}

TEST_F(PracticeFilesTest, EveryFileNameSaysSimulated) {
    WriteTrips(folder_, kSeed, 1);
    int files = 0;
    for (const auto& file : std::filesystem::directory_iterator(folder_)) {
        EXPECT_EQ(file.path().filename().string().rfind("simulated-", 0), 0U);
        ++files;
    }
    EXPECT_EQ(files, 5);
}

TEST_F(PracticeFilesTest, ReportsAFolderItCannotWriteTo) {
    std::ofstream(folder_) << "a file, not a folder";
    EXPECT_THROW(WriteTrips(folder_, kSeed, 1), std::exception);
}

TEST(PracticeTripTest, Cc07NoTwoTripsAreTheSame) {
    std::set<double> walls;
    std::set<double> means;
    for (std::uint32_t number = 1; number <= 2'000; ++number) {
        const PracticePlan plan = MakePlan(kSeed, number);
        EXPECT_TRUE(walls.insert(plan.box.wall_w_per_k).second);
        EXPECT_TRUE(means.insert(plan.day_mean).second);
    }
}

// Written out, because moving a trip to another set would spoil the test of an existing model.
TEST(PracticeTripTest, Cc07ATripNeverChangesSet) {
    std::map<PracticeSet, int> sizes;
    for (std::uint32_t number = 1; number <= 1'000; ++number) {
        ++sizes[SetOf(number)];
    }
    EXPECT_EQ(sizes[PracticeSet::kTrain], 600);
    EXPECT_EQ(sizes[PracticeSet::kValidation], 150);
    EXPECT_EQ(sizes[PracticeSet::kTest], 150);
    EXPECT_EQ(sizes[PracticeSet::kOtherBoxes], 100);
    EXPECT_EQ(SetOf(1), PracticeSet::kTrain);
    EXPECT_EQ(SetOf(12), PracticeSet::kValidation);
    EXPECT_EQ(SetOf(15), PracticeSet::kTest);
    EXPECT_EQ(SetOf(18), PracticeSet::kOtherBoxes);
    EXPECT_EQ(SetOf(20), PracticeSet::kTrain);
}

TEST(PracticeTripTest, Cc07OtherBoxesLieOutsideWhatTheOtherSetsContain) {
    double thinnest = 0;
    double heaviest = 0;
    for (std::uint32_t number = 1; number <= 2'000; ++number) {
        const BoxSettings box = MakePlan(kSeed, number).box;
        if (SetOf(number) != PracticeSet::kOtherBoxes) {
            thinnest = std::max(thinnest, box.wall_w_per_k);
            heaviest = std::max(heaviest, box.load_kg);
        }
    }
    for (std::uint32_t number = 1; number <= 2'000; ++number) {
        const BoxSettings box = MakePlan(kSeed, number).box;
        if (SetOf(number) == PracticeSet::kOtherBoxes) {
            EXPECT_GT(box.wall_w_per_k, thinnest);
            EXPECT_GT(box.load_kg, heaviest);
        }
    }
}

TEST(PracticeTripTest, Cc02CoversAllProfilesPacksAndLidOpenings) {
    std::map<Profile, int> profiles;
    std::set<double> pack_weights;
    int frozen = 0;
    int forgotten = 0;
    int never_opened = 0;
    for (std::uint32_t number = 1; number <= 500; ++number) {
        const PracticePlan plan = MakePlan(kSeed, number);
        ++profiles[plan.profile];
        pack_weights.insert(plan.box.ice_kg);
        frozen += plan.box.ice_celsius < 0 ? 1 : 0;
        never_opened += plan.lid_open.empty() ? 1U : 0U;
        for (const MinutePeriod& period : plan.lid_open) {
            forgotten += period.to - period.from >= 30 ? 1 : 0;
        }
        EXPECT_GE(plan.minutes, 6U * 60);
        EXPECT_LE(plan.minutes, 30U * 60);
    }
    EXPECT_EQ(profiles.size(), 3U);
    EXPECT_GT(profiles[Profile::kRedCells], 50);
    EXPECT_GT(profiles[Profile::kPlatelets], 50);
    EXPECT_EQ(pack_weights.size(), 9U);
    EXPECT_GT(frozen, 50);
    EXPECT_GT(forgotten, 30);
    EXPECT_GT(never_opened, 30);
}

// CC-07 needs trips that go wrong in both directions, trips that go well, and time to predict.
TEST(PracticeTripTest, Cc07EnoughTripsReachALimitAndEnoughDoNot) {
    constexpr std::uint32_t kTrips = 200;
    int cold = 0;
    int warm = 0;
    int early = 0;
    for (std::uint32_t number = 1; number <= kTrips; ++number) {
        const auto readings = RunTrip(MakePlan(kSeed, number), kSeed);
        const auto breach = FirstBreach(readings);
        if (breach) {
            ++(readings[*breach - 1].alarm == Alarm::kTooCold ? cold : warm);
            early += *breach <= 30 ? 1 : 0;
        }
    }
    EXPECT_GT(cold, 20);
    EXPECT_GT(warm, 40);
    EXPECT_GT(static_cast<int>(kTrips) - cold - warm, 40);
    EXPECT_LT(early, 10);
}

TEST(PracticeTripTest, Cc06KeepsFailedReadingsInsteadOfATemperature) {
    PracticePlan plan = MakePlan(kSeed, 1);
    plan.damaged_answers = 0.1;
    const auto readings = RunTrip(plan, kSeed);
    ASSERT_EQ(readings.size(), plan.minutes);
    const auto failed = std::count_if(readings.begin(), readings.end(), [](const auto& reading) {
        return reading.load.status == SensorStatus::kChecksumError;
    });
    EXPECT_NEAR(static_cast<double>(failed) / plan.minutes, 0.1, 0.05);
}

// The device finds a breach by comparing with the limits, so this repeats that from the readings.
TEST(PracticeTripTest, Cc08TheBreachIsTheFirstTemperatureOutsideTheLimits) {
    int breaches = 0;
    for (std::uint32_t number = 1; number <= 40; ++number) {
        const PracticePlan plan = MakePlan(kSeed, number);
        const auto readings = RunTrip(plan, kSeed);
        Limits limits;
        ASSERT_TRUE(FindLimits(plan.profile, limits));
        const auto outside = std::find_if(readings.begin(), readings.end(), [&](const auto& r) {
            return r.load.status == SensorStatus::kOk &&
                   (r.load.centi_celsius < limits.low || r.load.centi_celsius > limits.high);
        });
        const auto breach = FirstBreach(readings);
        ASSERT_EQ(breach.has_value(), outside != readings.end());
        if (breach) {
            EXPECT_EQ(*breach, outside - readings.begin() + 1);
            ++breaches;
        }
    }
    EXPECT_GT(breaches, 5);
}

TEST(PracticeTripTest, TheOutsideFollowsTheStayIndoors) {
    PracticePlan plan;
    plan.day_mean = 10;
    plan.day_swing = 5;
    plan.warmest_minute = 100;
    plan.indoors.push_back({{50, 60}, 21});
    EXPECT_DOUBLE_EQ(plan.OutsideTarget(100), 15);
    EXPECT_NEAR(plan.OutsideTarget(820), 5, 1e-9);
    EXPECT_DOUBLE_EQ(plan.OutsideTarget(50), 21);
    EXPECT_LT(plan.OutsideTarget(60), 16);
}

TEST(PracticeTripTest, TheAirProbeFollowsAChangeInSomeMinutes) {
    PracticePlan plan;
    plan.minutes = 120;
    plan.day_mean = 5;
    plan.indoors.push_back({{60, 120}, 21});
    const auto readings = RunTrip(plan, kSeed);
    EXPECT_NEAR(readings[58].air.centi_celsius, 500, 15);
    EXPECT_LT(readings[59].air.centi_celsius, 900);
    EXPECT_NEAR(readings[118].air.centi_celsius, 2100, 15);
}

TEST(PracticeTripTest, EachProbeHasItsOwnError) {
    PracticePlan plan;
    plan.minutes = 60;
    const auto exact = RunTrip(plan, kSeed);
    plan.load_error = 0.2;
    plan.air_error = -0.5;
    const auto wrong = RunTrip(plan, kSeed);
    for (std::size_t i = 0; i < exact.size(); ++i) {
        // Within one step of the probe, which is 0.0625 °C.
        ASSERT_NEAR(wrong[i].load.centi_celsius - exact[i].load.centi_celsius, 20, 7);
        ASSERT_NEAR(wrong[i].air.centi_celsius - exact[i].air.centi_celsius, -50, 7);
    }
}

TEST(PracticeTripTest, AnOpenLidLeavesAMarkInTheReadings) {
    PracticePlan plan;
    plan.minutes = 200;
    plan.day_mean = 30;
    const auto closed = RunTrip(plan, kSeed);
    plan.lid_open.push_back({50, 200});
    const auto open = RunTrip(plan, kSeed);
    EXPECT_EQ(closed[48].load, open[48].load);
    EXPECT_GT(open[199].load.centi_celsius, closed[199].load.centi_celsius + 100);
}

}  // namespace
