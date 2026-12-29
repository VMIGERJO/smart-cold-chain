// Cold chain M7: the commands over the USB cable (CC-01, CC-02, CC-06).
#include "cold_chain/console.hpp"

#include "device_bench.hpp"

using namespace cold_chain;

namespace {

class ConsoleTest : public DeviceBench {};

TEST_F(ConsoleTest, CC06_SetsTheClockAlsoIfItRuns) {
    EXPECT_EQ(Say("time 1900000000"), "ok");
    EXPECT_EQ(clock.seconds, 1'900'000'000U);
    EXPECT_EQ(Say("time 1900000060"), "ok");
    EXPECT_EQ(clock.seconds, 1'900'000'060U);
}

TEST_F(ConsoleTest, RefusesWhatItDoesNotUnderstand) {
    for (const char* line :
         {"", "help", "time", "time x", "time 0", "time -5", "time 4294967296", "time 5 6",
          "trip", "trip 0", "trip 4", "trip 12", "trip 1 erased", "probe", "probe both", "point 1",
          "point 0 5", "point 4 5", "point 1 500", "point 1 nan", "point 1 5 6", "status ",
          "key", "key 00"}) {
        EXPECT_EQ(Say(line), "unknown command") << line;
    }
    EXPECT_FALSE(clock.set);
}

TEST_F(ConsoleTest, CC02_StartsATrip) {
    EXPECT_EQ(Say("trip 3"), "ok trip 1");
    EXPECT_EQ(running->trips.Current().profile, Profile::kPlatelets);
    waves.SetInReach(false);
    Minute(22);
    EXPECT_EQ(Say("trip 1"), "not every reading was sent. Add \"erase\" to lose them");
    EXPECT_EQ(Stored().size(), 1U);
    EXPECT_EQ(Say("trip 1 erase"), "ok trip 2");
    EXPECT_TRUE(Stored().empty());
}

TEST_F(ConsoleTest, TellsWhatTheDeviceIsDoing) {
    Start();
    Minute();
    Minute();
    EXPECT_EQ(Say("status"),
              "trip 1 records 2 confirmed 2 torn 0 damaged 0 clock unset forecast on "
              "lid closed battery 5.15 radio paired");
    lid.is_open = true;
    EXPECT_NE(Say("status").find("lid open"), std::string::npos);
}

// The hash of 32 bytes of 0x02 starts with 75877bb4.
TEST_F(ConsoleTest, CC05_TakesARadioKey) {
    std::string digits;
    for (int i = 0; i < 32; ++i) {
        digits += "02";
    }
    EXPECT_EQ(Say(("key " + digits + "0").c_str()), "unknown command");
    EXPECT_EQ(Say(("key g" + digits.substr(1)).c_str()), "unknown command");
    EXPECT_EQ(device_keys.Key(), TestKey(1));
    Start();
    Minute();
    EXPECT_EQ(Say(("key " + digits).c_str()), "ok key 75877bb4");
    EXPECT_EQ(device_keys.Key(), TestKey(2));
    Minute();
    Minute();
    EXPECT_EQ(gateway.saved.next_sequence, 0U) << "the gateway still has the old key";
    device_key_flash.CorruptNextWrite();
    EXPECT_EQ(Say(("key " + digits).c_str()), "ok key 75877bb4") << "it has this one already";
    EXPECT_EQ(Say(("key 1" + digits.substr(1)).c_str()), "not saved");
}

TEST_F(ConsoleTest, CC01_RemembersTheOnlyProbe) {
    EXPECT_EQ(Say("probe load"), "plug in exactly one probe");
    probes.SetPlugged(kAirProbe, false);
    EXPECT_EQ(Say("probe load"), "ok 2801000000000029, restart to use it");
    EXPECT_EQ(numbers.numbers.load, kLoadProbe);
    probes.SetPlugged(kLoadProbe, false);
    probes.SetPlugged(kAirProbe, true);
    EXPECT_EQ(Say("probe air"), "ok 2802000000000070, restart to use it");
    EXPECT_EQ(numbers.numbers.load, kLoadProbe);
    EXPECT_EQ(numbers.numbers.air, kAirProbe);
    EXPECT_EQ(Say("probe load"), "ok 2802000000000070, restart to use it");
    EXPECT_EQ(numbers.numbers.air, ProbeId{}) << "a probe has one place";
    numbers.works = false;
    EXPECT_EQ(Say("probe air"), "not saved");
}

TEST_F(ConsoleTest, CC01_CalibratesTheLoadProbe) {
    // Invented: the probe shows 0.5 °C too much everywhere.
    probes.SetError(kLoadProbe, {0.5, 0, 0});
    EXPECT_EQ(Say("calibrate"), "measure the points 1, 2 and 3 first");
    probes.SetTemperature(kLoadProbe, -10);
    EXPECT_EQ(Say("point 1 -10"), "ok the probe shows -9.50");
    probes.SetTemperature(kLoadProbe, 20);
    EXPECT_EQ(Say("point 2 20.0"), "ok the probe shows 20.50");
    probes.SetTemperature(kLoadProbe, 50);
    EXPECT_EQ(Say("point 3 50"), "ok the probe shows 50.50");
    EXPECT_EQ(Say("calibrate"), "set the time first");
    Say("time 1900000000");
    EXPECT_EQ(Say("calibrate"), "ok calibration 1");
    EXPECT_EQ(Say("calibrate"), "measure the points 1, 2 and 3 first");
    Start();
    Minute(5);
    EXPECT_EQ(Stored().back().reading.load.centi_celsius, 500);
    EXPECT_EQ(Stored().back().reading.load.calibration, 1);
}

TEST_F(ConsoleTest, CC01_SaysWhyAPointFailed) {
    probes.SetDrift(kLoadProbe, 0.5);
    EXPECT_EQ(Say("point 1 5"), "the temperature is still changing");
    probes.SetPlugged(kLoadProbe, false);
    EXPECT_EQ(Say("point 1 5"), "the probe failed");
}

}  // namespace
