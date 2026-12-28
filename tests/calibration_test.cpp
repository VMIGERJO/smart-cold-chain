// Cold chain M2: three-point calibration (CC-01), here with simulated probes and invented errors.
#include "cold_chain/calibration.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>

#include <gtest/gtest.h>

#include "simulated_probes.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

StoredCalibration Example() { return {3, MakeCalibration(kLoadProbe)}; }

SensorReading Ok(int centi_celsius, std::uint16_t calibration = 0) {
    return {static_cast<std::int16_t>(centi_celsius), SensorStatus::kOk, calibration};
}

// Points: shown -960 for -1000, shown 2030 for 2000, shown 5080 for 5000.
TEST(Correct, CC01_IsExactAtTheThreePoints) {
    EXPECT_EQ(Correct(Ok(-960), Example()), Ok(-1000, 3));
    EXPECT_EQ(Correct(Ok(2030), Example()), Ok(2000, 3));
    EXPECT_EQ(Correct(Ok(5080), Example()), Ok(5000, 3));
}

TEST(Correct, CC01_FollowsAStraightLineBetweenPoints) {
    // Halfway between -960 and 2030 the correction is halfway between -40 and -30.
    EXPECT_EQ(Correct(Ok(535), Example()), Ok(500, 3));
    // A tenth of the way from 2030 to 5080: -30 and a tenth of the way to -80.
    EXPECT_EQ(Correct(Ok(2335), Example()), Ok(2300, 3));
}

TEST(Correct, CC01_KeepsTheLastCorrectionOutsideThePoints) {
    EXPECT_EQ(Correct(Ok(-5500), Example()), Ok(-5540, 3));
    EXPECT_EQ(Correct(Ok(12500), Example()), Ok(12420, 3));
}

TEST(Correct, RoundsTheSameWayAboveAndBelowZero) {
    StoredCalibration up{1, MakeCalibration(kLoadProbe)};
    up.calibration.points = {{{0, 0}, {1000, 1005}, {2000, 2005}}};
    StoredCalibration down = up;
    down.calibration.points = {{{0, 0}, {1000, 995}, {2000, 1995}}};
    // 0.5, 1.5 and 0.4 hundredths.
    EXPECT_EQ(Correct(Ok(100), up), Ok(101, 1));
    EXPECT_EQ(Correct(Ok(300), up), Ok(302, 1));
    EXPECT_EQ(Correct(Ok(80), up), Ok(80, 1));
    EXPECT_EQ(Correct(Ok(100), down), Ok(99, 1));
    EXPECT_EQ(Correct(Ok(300), down), Ok(298, 1));
    EXPECT_EQ(Correct(Ok(80), down), Ok(80, 1));
}

TEST(Correct, CC06_AFaultStaysAFault) {
    const SensorReading missing{0, SensorStatus::kMissing};
    EXPECT_EQ(Correct(missing, Example()), missing);
}

TEST(Correct, CC06_WithoutCalibrationTheReadingStaysAsItWas) {
    EXPECT_EQ(Correct(Ok(425), StoredCalibration{}), Ok(425));
}

// A warmer reading must never come out colder, even with the steepest corrections allowed.
TEST(Correct, CC01_NeverReversesTheOrderOfTemperatures) {
    StoredCalibration steep{1, MakeCalibration(kLoadProbe)};
    steep.calibration.points = {{{0, 200}, {900, 700}, {1400, 1600}}};
    ASSERT_EQ(Check(steep.calibration), CalibrationStatus::kOk);
    for (int centi = -500; centi < 1500; ++centi) {
        ASSERT_LE(Correct(Ok(centi), steep).centi_celsius,
                  Correct(Ok(centi + 1), steep).centi_celsius);
    }
}

TEST(CheckCalibration, CC01_AcceptsTheExample) {
    EXPECT_EQ(Check(MakeCalibration(kLoadProbe)), CalibrationStatus::kOk);
}

TEST(CheckCalibration, CC01_RefusesPointsOutOfOrderOrTooClose) {
    Calibration calibration = MakeCalibration(kLoadProbe);
    std::swap(calibration.points[0], calibration.points[1]);
    EXPECT_EQ(Check(calibration), CalibrationStatus::kPointsTooClose);

    calibration.points = {{{0, 0}, {500, 500}, {1000, 1000}}};
    EXPECT_EQ(Check(calibration), CalibrationStatus::kOk);
    calibration.points[2] = {999, 1000};
    EXPECT_EQ(Check(calibration), CalibrationStatus::kPointsTooClose);
    calibration.points[2] = {1000, 999};
    EXPECT_EQ(Check(calibration), CalibrationStatus::kPointsTooClose);
}

// Such a difference points to a typing mistake or a broken probe, which a correction would hide.
TEST(CheckCalibration, CC01_RefusesALargeCorrection) {
    for (std::size_t i = 0; i < 3; ++i) {
        for (const int sign : {-1, 1}) {
            Calibration calibration = MakeCalibration(kLoadProbe);
            CalibrationPoint& point = calibration.points[i];
            point.reference = static_cast<std::int16_t>(point.measured + sign * 200);
            EXPECT_EQ(Check(calibration), CalibrationStatus::kOk);
            point.reference = static_cast<std::int16_t>(point.measured + sign * 201);
            EXPECT_EQ(Check(calibration), CalibrationStatus::kCorrectionTooLarge);
        }
    }
}

TEST(CheckCalibration, RefusesACalibrationWithoutDate) {
    Calibration calibration = MakeCalibration(kLoadProbe);
    calibration.unix_seconds = 0;
    EXPECT_EQ(Check(calibration), CalibrationStatus::kNoDate);
}

class OneProbe : public ::testing::Test {
protected:
    OneProbe() { bus.Add(kLoadProbe, 20); }

    SimulatedProbes bus{1};
    Ds18b20 probe{bus, kLoadProbe};
    CalibrationPoint point;
};

TEST_F(OneProbe, CC01_MeasuresAPoint) {
    bus.SetError(kLoadProbe, {0.5, 0, 0});
    ASSERT_EQ(MeasurePoint(probe, bus, 2000, point), CalibrationStatus::kOk);
    EXPECT_EQ(point.measured, 2050);
    EXPECT_EQ(point.reference, 2000);
    EXPECT_EQ(bus.WaitedMs(), 10 * kConversionMs);
}

TEST_F(OneProbe, CC01_RefusesAPointWhileTheTemperatureStillMoves) {
    bus.SetDrift(kLoadProbe, 0.03);
    EXPECT_EQ(MeasurePoint(probe, bus, 2000, point), CalibrationStatus::kNotSteady);
    bus.SetDrift(kLoadProbe, 0.01);
    EXPECT_EQ(MeasurePoint(probe, bus, 2000, point), CalibrationStatus::kOk);
}

TEST_F(OneProbe, CC06_RefusesAPointFromAFailingProbe) {
    bus.SetPlugged(kLoadProbe, false);
    EXPECT_EQ(MeasurePoint(probe, bus, 2000, point), CalibrationStatus::kProbeFailed);
    EXPECT_EQ(point.measured, 0);
}

// 1,000 invented probes that are up to about 2 °C off, each calibrated at -10, 20 and 50 °C and then
// checked at every tenth of a degree. The reference is taken as exact, which no real one is.
TEST(Calibration, CC01_BringsSimulatedProbesWithinHalfADegree) {
    std::mt19937 random(7);
    std::uniform_real_distribution<double> at_20(-1.3, 1.3);
    std::uniform_real_distribution<double> per_degree(-0.01, 0.01);
    std::uniform_real_distribution<double> per_degree_squared(-0.0003, 0.0003);
    int outside_before = 0;
    double largest_after = 0;
    for (int n = 0; n < 1000; ++n) {
        SimulatedProbes bus{1};
        bus.Add(kLoadProbe, 0);
        const ProbeError error{at_20(random), per_degree(random), per_degree_squared(random)};
        bus.SetError(kLoadProbe, error);
        Ds18b20 probe(bus, kLoadProbe);

        StoredCalibration stored{1, MakeCalibration(kLoadProbe)};
        const std::array<std::int16_t, 3> references{-1000, 2000, 5000};
        for (std::size_t i = 0; i < references.size(); ++i) {
            bus.SetTemperature(kLoadProbe, references[i] / 100.0);
            ASSERT_EQ(MeasurePoint(probe, bus, references[i], stored.calibration.points[i]),
                      CalibrationStatus::kOk);
        }
        ASSERT_EQ(Check(stored.calibration), CalibrationStatus::kOk);

        bool was_outside = false;
        for (int tenths = -100; tenths <= 500; ++tenths) {
            bus.SetTemperature(kLoadProbe, tenths / 10.0);
            probe.Start();
            bus.WaitMs(kConversionMs);
            const SensorReading raw = probe.Read();
            ASSERT_EQ(raw.status, SensorStatus::kOk);
            const SensorReading corrected = Correct(raw, stored);
            was_outside = was_outside || std::abs(raw.centi_celsius - tenths * 10) > 50;
            largest_after =
                std::max(largest_after, std::abs(corrected.centi_celsius / 100.0 - tenths / 10.0));
        }
        outside_before += was_outside ? 1 : 0;
    }
    EXPECT_GT(outside_before, 500);
    EXPECT_LT(largest_after, 0.2);
    RecordProperty("outside_before", outside_before);
    RecordProperty("largest_after", std::to_string(largest_after));
}

}  // namespace
