// Cold chain M7: the device as its user meets it, with one button and a display.
#include "cold_chain/device.hpp"

#include "device_bench.hpp"

using namespace cold_chain;

namespace {

class DeviceTest : public DeviceBench {};

TEST_F(DeviceTest, CC02_ANewDeviceAsksForItsLimits) {
    EXPECT_TRUE(Shows("LIMITS?", 3));
    EXPECT_TRUE(Shows("2 TO 8", 3));
    EXPECT_TRUE(Shows("COLD STORAGE"));
    Press();
    EXPECT_TRUE(Shows("RED CELLS"));
    EXPECT_TRUE(Shows("2 TO 6", 3));
    Press();
    EXPECT_TRUE(Shows("PLATELETS"));
    EXPECT_TRUE(Shows("20 TO 24", 3));
    Press();
    EXPECT_TRUE(Shows("COLD STORAGE"));
    Press();
    Hold();
    EXPECT_EQ(running->trips.Current().profile, Profile::kRedCells);
    EXPECT_TRUE(running->trips.Current().simulated);
    EXPECT_EQ(running->trips.Current().device_id, MakeTrip().device_id);
    Minute();
    EXPECT_TRUE(Shows("OK", 3));
    EXPECT_TRUE(Shows("5.0", 5));
    EXPECT_TRUE(Shows("LIMIT 2 TO 6"));
    Minute();  // the duty cycle leaves no room for two messages in the first minute
    EXPECT_TRUE(Shows("ALL SENT"));
}

TEST_F(DeviceTest, CC02_WithoutATripTheQuestionStays) {
    Minute(30);
    Seconds(100);
    EXPECT_TRUE(Shows("LIMITS?", 3));
    EXPECT_FALSE(pins.now.sound) << "it knows no limits yet";
}

TEST_F(DeviceTest, CC10_AShortPressStopsTheSoundAndKeepsTheLight) {
    Start();
    Minute(9);
    EXPECT_TRUE(Shows("TOO WARM", 3));
    EXPECT_TRUE(Shows("9.0", 5));
    EXPECT_TRUE(pins.now.sound);
    EXPECT_TRUE(pins.now.light);
    Press();
    EXPECT_FALSE(pins.now.sound);
    EXPECT_TRUE(pins.now.light);
    EXPECT_TRUE(Shows("TOO WARM", 3));
    Minute(9);
    EXPECT_FALSE(pins.now.sound);
    Minute(1);
    EXPECT_TRUE(Shows("TOO COLD", 3));
    EXPECT_TRUE(pins.now.sound) << "another alarm";
}

TEST_F(DeviceTest, CC10_TheSoundIsBackRightAfterARestart) {
    Start();
    Minute(9);
    pins.now = {};
    Restart();
    EXPECT_TRUE(pins.now.sound) << "before the first measurement";
    EXPECT_TRUE(Shows("TOO WARM", 3));
    EXPECT_TRUE(Shows("--.-", 5));
}

TEST_F(DeviceTest, CC10_ALostProbeSaysSo) {
    Start();
    probes.SetPlugged(kLoadProbe, false);
    for (int i = 0; i < 3; ++i) {
        Minute();
    }
    EXPECT_TRUE(Shows("NO READING"));
    EXPECT_TRUE(Shows("--.-", 5));
    EXPECT_TRUE(pins.now.sound);
}

TEST_F(DeviceTest, CC10_ShowsAnOpenLidWithinASecond) {
    Start();
    clock.Set(1'900'000'000);
    Minute();
    EXPECT_TRUE(Shows("TRIP 1"));
    lid.is_open = true;
    Seconds(1);
    EXPECT_TRUE(Shows("LID OPEN"));
    EXPECT_FALSE(pins.now.sound) << "someone has to open the box to load it";
    lid.is_open = false;
    Seconds(1);
    EXPECT_TRUE(Shows("TRIP 1"));
}

TEST_F(DeviceTest, CC05_SaysThatItHasNoKeyAndGoesOnStoring) {
    device_key_flash.EraseSector(0);
    ASSERT_TRUE(device_keys.Load());
    Start();
    Minute();
    Minute(9);
    EXPECT_TRUE(Shows("TOO WARM", 3));
    EXPECT_TRUE(Shows("2 NOT SENT"));
    EXPECT_TRUE(Shows("NOT PAIRED"));
    EXPECT_EQ(Stored().size(), 2U);
    EXPECT_TRUE(waves.Transmissions().empty());
}

TEST_F(DeviceTest, CC04_CC10_ShowsALowBattery) {
    Start();
    battery.millivolts = 4'200;
    for (int i = 0; i < 3; ++i) {
        Minute();
    }
    EXPECT_TRUE(Shows("LOW BATTERY"));
    EXPECT_TRUE(Shows("5.0", 5));
    EXPECT_FALSE(pins.now.sound);
}

TEST_F(DeviceTest, CC10_TheMenuGoesAwayByItself) {
    Start();
    Minute();
    Hold();
    EXPECT_TRUE(Shows("LIMITS?", 3));
    Seconds(29);
    Press();
    Seconds(29);
    EXPECT_TRUE(Shows("LIMITS?", 3));
    Seconds(1);
    EXPECT_TRUE(Shows("OK", 3));
    EXPECT_EQ(running->trips.Current().number, 1U);
}

TEST_F(DeviceTest, CC10_AnAlarmClosesTheMenu) {
    Start();
    Minute();
    Hold();
    Minute(9);
    EXPECT_TRUE(Shows("TOO WARM", 3));
    Hold();
    Minute(9);
    EXPECT_TRUE(Shows("LIMITS?", 3)) << "the alarm was already there";
}

TEST_F(DeviceTest, CC05_AsksBeforeItErasesReadingsThatWereNotSent) {
    Start();
    waves.SetInReach(false);
    Minute();
    Minute();
    EXPECT_TRUE(Shows("2 NOT SENT"));
    Hold();
    Hold();
    EXPECT_TRUE(Shows("NOT SENT", 3));
    EXPECT_TRUE(Shows("2 READINGS"));
    EXPECT_TRUE(Shows("WILL BE LOST"));
    Press();
    EXPECT_TRUE(Shows("OK", 3));
    EXPECT_EQ(Stored().size(), 2U);

    Hold();
    Hold();
    Hold();
    EXPECT_EQ(running->trips.Current().number, 2U);
    EXPECT_TRUE(Stored().empty());
    EXPECT_TRUE(Shows("ALL SENT"));
}

TEST_F(DeviceTest, CC06_CountsOnFromTheLastRecordWithoutAClock) {
    Start();
    Minute();
    EXPECT_TRUE(Shows("CLOCK NOT SET"));
    clock.Set(1'900'000'000);
    Minute();
    CutPower();
    Minute();
    const std::vector<Record> stored = Stored();
    ASSERT_EQ(stored.size(), 3U);
    EXPECT_FALSE(stored[0].reading.clock_was_set);
    EXPECT_EQ(stored[0].reading.unix_seconds, 60U);
    EXPECT_TRUE(stored[1].reading.clock_was_set);
    EXPECT_FALSE(stored[2].reading.clock_was_set);
    EXPECT_EQ(stored[2].reading.unix_seconds, 1'900'000'120U);
}

TEST_F(DeviceTest, CC06_TheGatewaySetsTheClockOnlyOnce) {
    gateway.seconds = 1'900'000'000;
    Start();
    Minute();
    EXPECT_EQ(clock.seconds, 1'900'000'000U);
    Minute();
    EXPECT_FALSE(Shows("CLOCK NOT SET"));
    EXPECT_TRUE(Stored().back().reading.clock_was_set);
    // A question follows a restart, but the clock still runs.
    gateway.seconds = 1'700'000'000;
    Restart();
    Minute();
    EXPECT_EQ(clock.seconds, 1'900'000'120U);
}

TEST_F(DeviceTest, CC06_ATripSaysWhetherTheClockWasSet) {
    Start();
    EXPECT_FALSE(running->trips.Current().clock_was_set);
    clock.Set(1'900'000'000);
    Start();
    EXPECT_TRUE(running->trips.Current().clock_was_set);
}

TEST_F(DeviceTest, CC08_AHangingModelCostsOneRestart) {
    Start();
    model.hangs = true;
    EXPECT_THROW(Minute(9), Hang);
    EXPECT_TRUE(pins.now.sound) << "the alarm comes before the forecast";
    EXPECT_EQ(Stored().size(), 1U) << "so does the record";
    clock.Set(1'900'000'000);
    Restart();
    Minute(9);
    Minute(9);
    EXPECT_TRUE(Shows("TOO WARM", 3));
    EXPECT_TRUE(Shows("NO FORECAST"));
    EXPECT_EQ(Stored().size(), 3U);
    model.hangs = false;
    CutPower();
    Minute(9);
    EXPECT_FALSE(running->predictor.IsOff());
}

TEST_F(DeviceTest, CC08_SaysThatItsMemoryFails) {
    Start();
    Minute();
    trip_flash.FailNextRead();
    Restart();
    EXPECT_TRUE(Shows("NO MEMORY", 3));
    EXPECT_TRUE(pins.now.sound);
    Press();
    EXPECT_FALSE(pins.now.sound);
    EXPECT_TRUE(pins.now.light);
    Minute();
    EXPECT_TRUE(Shows("OK", 3)) << "the next minute tries again";
    EXPECT_FALSE(pins.now.light);
    EXPECT_EQ(Stored().size(), 2U);
}

TEST_F(DeviceTest, CC05_AFailingMemoryIsNotErasedWithoutAsking) {
    Start();
    Minute();
    trip_flash.FailNextRead();
    Restart();
    Hold();
    Hold();
    EXPECT_TRUE(Shows("OLD READINGS"));
    Press();
    Minute();
    EXPECT_EQ(Stored().size(), 2U);
}

TEST_F(DeviceTest, CC08_SaysThatTheMemoryIsFullAndGoesOnWarning) {
    Start();
    for (int i = 0; i < 65; ++i) {
        Minute();
    }
    EXPECT_TRUE(Shows("MEMORY FULL"));
    Minute(9);
    EXPECT_TRUE(Shows("TOO WARM", 3));
}

// Every number of digits has to fit, and what is negative or just below zero has to look right.
TEST_F(DeviceTest, CC10_ShowsEveryTemperatureInOneDecimal) {
    Start();
    for (const auto& [celsius, text] : std::vector<std::pair<double, const char*>>{
             {-21.4, "-21.4"}, {0, "0.0"}, {-0.0625, "-0.1"}, {-4, "-4.0"}, {7.9375, "7.9"},
             {7.9632, "7.9"}, {50, "50.0"}}) {
        Minute(celsius);
        EXPECT_TRUE(Shows(text, 5));
    }
}

}  // namespace
