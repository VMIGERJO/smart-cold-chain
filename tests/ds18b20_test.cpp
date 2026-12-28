// Cold chain M1: reading two temperature probes, here simulated, with faults.
#include "cold_chain/ds18b20.hpp"

#include <gtest/gtest.h>

#include "simulated_probes.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

class TwoProbes : public ::testing::Test {
protected:
    TwoProbes() {
        bus.Add(kAirProbe, 21.5);
        bus.Add(kLoadProbe, 4.25);
    }
    Reading Measure() {
        Reading reading;
        MeasureTemperatures(load, air, bus, reading);
        return reading;
    }
    static SensorReading Ok(int centi_celsius) {
        return {static_cast<std::int16_t>(centi_celsius), SensorStatus::kOk};
    }

    SimulatedProbes bus{1};
    Ds18b20 load{bus, kLoadProbe};
    Ds18b20 air{bus, kAirProbe};
};

TEST_F(TwoProbes, CC06_EachProbeGoesToItsOwnField) {
    const Reading reading = Measure();
    EXPECT_EQ(reading.load, Ok(425));
    EXPECT_EQ(reading.air, Ok(2150));
}

TEST_F(TwoProbes, MeasuresBothInOneWait) {
    Measure();
    EXPECT_EQ(bus.WaitedMs(), kConversionMs);
}

TEST_F(TwoProbes, EveryMeasurementIsFresh) {
    Measure();
    bus.SetTemperature(kLoadProbe, 9.0);
    EXPECT_EQ(Measure().load, Ok(900));
}

// The table in the DS18B20 datasheet, rounded to hundredths. The -10 to +50 °C of CC-01 is inside.
TEST_F(TwoProbes, CC01_ConvertsTheDatasheetExamples) {
    const std::vector<std::pair<double, int>> examples{
        {125, 12500}, {25.0625, 2506}, {10.125, 1013},    {0.5, 50},   {0, 0},
        {-0.5, -50},  {-10.125, -1013}, {-25.0625, -2506}, {-55, -5500}};
    for (const auto& [celsius, expected] : examples) {
        bus.SetTemperature(kLoadProbe, celsius);
        EXPECT_EQ(Measure().load, Ok(expected)) << celsius;
    }
}

// Only the calculation. The accuracy of a real probe is a hardware gate.
TEST_F(TwoProbes, CC01_CalculationAddsLessThanFourHundredths) {
    for (int centi = -1000; centi <= 5000; ++centi) {
        bus.SetTemperature(kLoadProbe, centi / 100.0);
        const SensorReading load_reading = Measure().load;
        ASSERT_EQ(load_reading.status, SensorStatus::kOk);
        ASSERT_NEAR(load_reading.centi_celsius, centi, 4);
    }
}

TEST_F(TwoProbes, CC06_UnpluggedProbeIsMissingAndTheOtherStillWorks) {
    bus.SetPlugged(kLoadProbe, false);
    Reading reading = Measure();
    EXPECT_EQ(reading.load.status, SensorStatus::kMissing);
    EXPECT_EQ(reading.air, Ok(2150));

    bus.SetPlugged(kAirProbe, false);
    reading = Measure();
    EXPECT_EQ(reading.load.status, SensorStatus::kMissing);
    EXPECT_EQ(reading.air.status, SensorStatus::kMissing);

    bus.SetPlugged(kLoadProbe, true);
    EXPECT_EQ(Measure().load, Ok(425));
}

TEST_F(TwoProbes, CC06_UnpluggedWhileMeasuring) {
    load.Start();
    bus.WaitMs(kConversionMs);
    bus.SetPlugged(kLoadProbe, false);
    EXPECT_EQ(load.Read().status, SensorStatus::kMissing);
}

// A probe that restarts holds 85 °C, with a correct checksum. It must not be logged as heat.
TEST_F(TwoProbes, CC06_RestartedProbeIsNotReportedAs85Degrees) {
    load.Start();
    bus.WaitMs(100);
    bus.PowerCycle();
    bus.WaitMs(kConversionMs);
    EXPECT_EQ(load.Read().status, SensorStatus::kNotMeasured);
}

TEST_F(TwoProbes, CC06_ReadWithoutStartIsNotAMeasurement) {
    Measure();
    EXPECT_EQ(load.Read().status, SensorStatus::kNotMeasured);
}

// The probe still holds the previous temperature, with a correct checksum.
TEST_F(TwoProbes, CC06_OldTemperatureIsNotReportedAsNew) {
    Measure();
    bus.SetTemperature(kLoadProbe, 12.0);
    bus.IgnoreNextStart(kLoadProbe);
    const Reading reading = Measure();
    EXPECT_EQ(reading.load.status, SensorStatus::kNotMeasured);
    EXPECT_EQ(reading.air, Ok(2150));
}

TEST_F(TwoProbes, CC06_ReadsAgainAfterNoise) {
    bus.CorruptNextResults(2);
    EXPECT_EQ(Measure().load, Ok(425));
}

TEST_F(TwoProbes, CC06_LastingNoiseIsAChecksumError) {
    for (int i = 0; i < 5000; ++i) {
        bus.CorruptNextResults(1000);
        const Reading reading = Measure();
        ASSERT_EQ(reading.load.status, SensorStatus::kChecksumError);
        ASSERT_EQ(reading.air.status, SensorStatus::kChecksumError);
    }
}

TEST_F(TwoProbes, CC06_ShortedWireIsMissing) {
    bus.SetShorted(true);
    const Reading reading = Measure();
    EXPECT_EQ(reading.load.status, SensorStatus::kMissing);
    EXPECT_EQ(reading.air.status, SensorStatus::kMissing);
}

// All zeros has a correct checksum and would otherwise read as 0.00 °C, inside a freezing alarm.
TEST_F(TwoProbes, CC06_ShortDuringAReadIsNotZeroDegrees) {
    load.Start();
    bus.WaitMs(kConversionMs);
    bus.ShortAfterNextReset();
    EXPECT_NE(load.Read().status, SensorStatus::kOk);
}

TEST_F(TwoProbes, UsesFullResolutionWhateverTheProbeHasSaved) {
    bus.SetSavedResolution(kLoadProbe, 9);
    bus.SetTemperature(kLoadProbe, 4.3125);
    EXPECT_EQ(Measure().load, Ok(431));
}

TEST_F(TwoProbes, CC06_OutsideTheRangeOfTheProbe) {
    bus.SetTemperature(kLoadProbe, 125.5);
    EXPECT_EQ(Measure().load.status, SensorStatus::kOutOfRange);
    bus.SetTemperature(kLoadProbe, -55.5);
    EXPECT_EQ(Measure().load.status, SensorStatus::kOutOfRange);
}

// The published check value of this CRC, for the text "123456789".
TEST(OneWireCrc, MatchesPublishedCheckValue) {
    const std::array<std::uint8_t, 9> text{'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    EXPECT_EQ(OneWireCrc(text.data(), text.size()), 0xA1);
}

}  // namespace
