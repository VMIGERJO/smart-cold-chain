// The low battery warning. The voltages are invented; docs/battery.md tells where the level is from.
#include "cold_chain/battery.hpp"

#include <gtest/gtest.h>

#include "test_support.hpp"

using namespace cold_chain;

namespace {

class Battery : public ::testing::Test {
protected:
    Reading Measure(std::uint32_t millivolts) {
        pack.millivolts = millivolts;
        Reading reading;
        watch.Measure(pack, reading);
        return reading;
    }
    FakeBattery pack;
    BatteryWatch watch;
};

TEST_F(Battery, CC06_KeepsTheVoltageInStepsOf25Millivolts) {
    EXPECT_EQ(Measure(5'490).battery, 220);  // 5.5 V
    EXPECT_EQ(Measure(4'350).battery, 174);
    EXPECT_EQ(Measure(0).battery, 1) << "0 would mean that it was not measured";
    EXPECT_EQ(Measure(9'000).battery, 255);
}

TEST_F(Battery, CC04_WarnsAfterThreeLowReadingsInARow) {
    for (const std::uint32_t millivolts : {4'349U, 4'349U, 4'350U, 4'349U, 4'349U}) {
        EXPECT_FALSE(Measure(millivolts).battery_is_low);
    }
    EXPECT_TRUE(Measure(4'349).battery_is_low);
    EXPECT_TRUE(watch.IsLow());
}

TEST_F(Battery, CC04_TheWarningStaysUntilTheCellsAreChanged) {
    for (int i = 0; i < 3; ++i) {
        Measure(4'300);
    }
    // Cells recover a little when they rest or get warmer.
    EXPECT_TRUE(Measure(4'640).battery_is_low);
    EXPECT_FALSE(Measure(4'650).battery_is_low);
    EXPECT_FALSE(Measure(4'300).battery_is_low) << "counts from the start again";
}

TEST_F(Battery, CC04_AFailedMeasurementChangesNothing) {
    for (int i = 0; i < 2; ++i) {
        Measure(4'300);
    }
    pack.works = false;
    const Reading failed = Measure(4'300);
    EXPECT_EQ(failed.battery, kBatteryNotMeasured);
    EXPECT_FALSE(failed.battery_is_low);
    pack.works = true;
    EXPECT_TRUE(Measure(4'300).battery_is_low);
    pack.works = false;
    EXPECT_TRUE(Measure(5'400).battery_is_low);
}

TEST_F(Battery, CC04_ContinuesAfterARestart) {
    watch.Resume(true);
    EXPECT_TRUE(Measure(4'500).battery_is_low);
    EXPECT_FALSE(Measure(5'370).battery_is_low) << "new cells";
}

// The maker's curve for one cell at 1 mA and 21 °C, read from a printed graph: hours and volts.
TEST_F(Battery, CC04_TheMakersCurveLeavesTimeForATrip) {
    const std::vector<std::pair<double, double>> curve{
        {0, 1.72},   {1'000, 1.70}, {1'800, 1.67}, {2'050, 1.58}, {2'600, 1.54}, {3'000, 1.50},
        {3'200, 1.48}, {3'350, 1.44}, {3'430, 1.39}, {3'460, 1.2},  {3'480, 0.8}};
    double warned = 0;
    for (std::size_t i = 1; i < curve.size() && warned == 0; ++i) {
        const auto [from, high] = curve[i - 1];
        const auto [to, low] = curve[i];
        for (double hour = from; hour < to && warned == 0; hour += 1.0 / 60) {
            const double volts = high + (low - high) * (hour - from) / (to - from);
            if (Measure(static_cast<std::uint32_t>(3'000 * volts)).battery_is_low) {
                warned = hour;
            }
        }
    }
    // A trip of 48 hours at the estimated 1.7 mA takes 82 mAh.
    EXPECT_GT(3'480 - warned, 82);
    EXPECT_LT(3'480 - warned, 348) << "a tenth of the battery is too much to throw away";
}

}  // namespace
