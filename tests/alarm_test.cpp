// Cold chain M4: the alarm profiles (CC-02, CC-03) and the threshold alarm (CC-08).
#include "cold_chain/alarm.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <string>

using namespace cold_chain;

namespace {

SensorReading At(int centi_celsius) {
    return {static_cast<std::int16_t>(centi_celsius), SensorStatus::kOk};
}

AlarmMonitor MonitorFor(Profile profile) {
    Limits limits;
    EXPECT_TRUE(FindLimits(profile, limits));
    return AlarmMonitor(limits);
}

TEST(Alarm, CC02_ProfilesHaveTheirLimits) {
    Limits limits;
    ASSERT_TRUE(FindLimits(Profile::kCold, limits));
    EXPECT_EQ(limits, (Limits{200, 800}));
    ASSERT_TRUE(FindLimits(Profile::kRedCells, limits));
    EXPECT_EQ(limits, (Limits{200, 600}));
    ASSERT_TRUE(FindLimits(Profile::kPlatelets, limits));
    EXPECT_EQ(limits, (Limits{2000, 2400}));
    EXPECT_FALSE(FindLimits(static_cast<Profile>(0), limits));
    EXPECT_FALSE(FindLimits(static_cast<Profile>(4), limits));
}

// Every temperature that fits in a record, for every profile.
TEST(Alarm, CC02_CC08_OneReadingOutsideTheLimitsIsEnough) {
    for (const Profile profile : {Profile::kCold, Profile::kRedCells, Profile::kPlatelets}) {
        Limits limits;
        ASSERT_TRUE(FindLimits(profile, limits));
        for (int celsius = INT16_MIN; celsius <= INT16_MAX; ++celsius) {
            AlarmMonitor monitor(limits);
            const Alarm expected = celsius < limits.low    ? Alarm::kTooCold
                                   : celsius > limits.high ? Alarm::kTooWarm
                                                           : Alarm::kNone;
            ASSERT_EQ(monitor.Update(At(celsius)), expected) << celsius;
        }
    }
}

// The load cools down at random speeds, and the probe reads up to 0.5 °C too warm or too cold.
TEST(Alarm, CC03_LowAlarmComesBeforePlusOne) {
    std::mt19937 random(1);
    std::uniform_real_distribution<double> speed(0.001, 0.5);  // °C a minute
    std::uniform_real_distribution<double> error(-0.5, 0.5);
    std::uniform_real_distribution<double> start(3, 7);
    for (int run = 0; run < 20'000; ++run) {
        AlarmMonitor monitor = MonitorFor(Profile::kCold);
        const double cooling = speed(random);
        const double off = error(random);
        double load = start(random);
        while (monitor.Update(At(static_cast<int>(std::lround((load + off) * 100)))) !=
               Alarm::kTooCold) {
            load -= cooling;
            ASSERT_GT(load, 0) << "no alarm at all";
        }
        ASSERT_GE(load, 0.99) << "cooling " << cooling << " with a probe that is off by " << off;
    }
}

TEST(Alarm, CC08_EndsOnlyWellInsideTheLimits) {
    AlarmMonitor monitor = MonitorFor(Profile::kCold);
    EXPECT_EQ(monitor.Update(At(801)), Alarm::kTooWarm);
    EXPECT_EQ(monitor.Update(At(800)), Alarm::kTooWarm);
    EXPECT_EQ(monitor.Update(At(781)), Alarm::kTooWarm);
    EXPECT_EQ(monitor.Update(At(780)), Alarm::kNone);
    EXPECT_EQ(monitor.Update(At(800)), Alarm::kNone);
    EXPECT_EQ(monitor.Update(At(199)), Alarm::kTooCold);
    EXPECT_EQ(monitor.Update(At(219)), Alarm::kTooCold);
    EXPECT_EQ(monitor.Update(At(220)), Alarm::kNone);
}

TEST(Alarm, CC08_GoesStraightFromTooColdToTooWarm) {
    AlarmMonitor monitor = MonitorFor(Profile::kRedCells);
    EXPECT_EQ(monitor.Update(At(100)), Alarm::kTooCold);
    EXPECT_EQ(monitor.Update(At(700)), Alarm::kTooWarm);
    EXPECT_EQ(monitor.Update(At(210)), Alarm::kNone);
}

TEST(Alarm, CC08_WarnsWhenTheProbeKeepsFailing) {
    for (const SensorStatus status : {SensorStatus::kMissing, SensorStatus::kOutOfRange,
                                      SensorStatus::kChecksumError, SensorStatus::kNotMeasured}) {
        AlarmMonitor monitor = MonitorFor(Profile::kCold);
        const SensorReading failed{0, status};
        EXPECT_EQ(monitor.Update(failed), Alarm::kNone);
        EXPECT_EQ(monitor.Update(failed), Alarm::kNone);
        EXPECT_EQ(monitor.Update(At(500)), Alarm::kNone);
        EXPECT_EQ(monitor.Update(failed), Alarm::kNone);
        EXPECT_EQ(monitor.Update(failed), Alarm::kNone);
        EXPECT_EQ(monitor.Update(failed), Alarm::kNoReading);
        EXPECT_EQ(monitor.Update(failed), Alarm::kNoReading);
        EXPECT_EQ(monitor.Update(At(500)), Alarm::kNone);
    }
}

// Without a reading nobody knows that the load is all right again.
TEST(Alarm, CC08_AFailingProbeDoesNotEndATemperatureAlarm) {
    AlarmMonitor monitor = MonitorFor(Profile::kCold);
    monitor.Update(At(900));
    for (int i = 0; i < 100; ++i) {
        EXPECT_EQ(monitor.Update({0, SensorStatus::kMissing}), Alarm::kTooWarm);
    }
    EXPECT_EQ(monitor.Update(At(500)), Alarm::kNone);
}

TEST(Alarm, CC10_SoundLightAndTextStartTogether) {
    AlarmMonitor monitor = MonitorFor(Profile::kCold);
    EXPECT_FALSE(monitor.Output().sound);
    EXPECT_FALSE(monitor.Output().light);
    EXPECT_EQ(monitor.Output().text, std::string("OK"));
    monitor.Update(At(900));
    EXPECT_TRUE(monitor.Output().sound);
    EXPECT_TRUE(monitor.Output().light);
    EXPECT_EQ(monitor.Output().text, std::string("TOO WARM"));
    monitor.Update(At(100));
    EXPECT_EQ(monitor.Output().text, std::string("TOO COLD"));
    monitor.Resume(Alarm::kNoReading);
    EXPECT_EQ(monitor.Output().text, std::string("NO READING"));
}

TEST(Alarm, CC10_AcknowledgingStopsOnlyTheSoundOfThisAlarm) {
    AlarmMonitor monitor = MonitorFor(Profile::kCold);
    monitor.Update(At(900));
    monitor.Acknowledge();
    monitor.Update(At(950));
    EXPECT_FALSE(monitor.Output().sound);
    EXPECT_TRUE(monitor.Output().light);
    EXPECT_EQ(monitor.Output().text, std::string("TOO WARM"));
    // The next alarm sounds again.
    monitor.Update(At(500));
    monitor.Update(At(900));
    EXPECT_TRUE(monitor.Output().sound);
    // So does a different one.
    monitor.Acknowledge();
    monitor.Update(At(100));
    EXPECT_TRUE(monitor.Output().sound);
}

TEST(Alarm, CC10_AcknowledgingWithoutAnAlarmDoesNotSilenceTheNextOne) {
    AlarmMonitor monitor = MonitorFor(Profile::kCold);
    monitor.Acknowledge();
    monitor.Update(At(900));
    EXPECT_TRUE(monitor.Output().sound);
}

TEST(Alarm, CC08_ContinuesAfterARestart) {
    AlarmMonitor monitor = MonitorFor(Profile::kCold);
    monitor.Resume(Alarm::kTooWarm);
    EXPECT_TRUE(monitor.Output().sound);
    EXPECT_EQ(monitor.Update(At(790)), Alarm::kTooWarm) << "not yet well inside the limits";
    EXPECT_EQ(monitor.Update(At(700)), Alarm::kNone);
}

}  // namespace
