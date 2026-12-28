// Cold chain M2: calibrations stay in flash through a power cut, here simulated.
#include "cold_chain/calibration_store.hpp"

#include <gtest/gtest.h>

#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

bool FailingSha256(const std::uint8_t*, std::size_t, Digest&) { return false; }

class CalibrationStoreTest : public ::testing::Test {
protected:
    // Differs for every `n`.
    static Calibration Numbered(int n, const ProbeId& probe = kLoadProbe) {
        Calibration calibration = MakeCalibration(probe);
        calibration.unix_seconds += static_cast<std::uint32_t>(n);
        calibration.points[1].measured = static_cast<std::int16_t>(2030 + n);
        return calibration;
    }
    StoredCalibration Find(const ProbeId& probe) {
        StoredCalibration found;
        EXPECT_EQ(store.Find(probe, found), StoreStatus::kOk);
        return found;
    }

    SimulatedFlash flash{kSectorSize, 1};
    CalibrationStore store{flash, HostSha256};
    std::uint16_t number = 0;
};

TEST_F(CalibrationStoreTest, CC06_EmptyStoreMeansNotCalibrated) {
    EXPECT_EQ(Find(kLoadProbe).number, kNotCalibrated);
}

TEST_F(CalibrationStoreTest, CC01_KeepsEveryField) {
    ASSERT_EQ(store.Add(Numbered(5), number), StoreStatus::kOk);
    EXPECT_EQ(number, 1);
    const StoredCalibration found = Find(kLoadProbe);
    EXPECT_EQ(found.number, 1);
    EXPECT_EQ(found.calibration, Numbered(5));
}

TEST_F(CalibrationStoreTest, CC01_UsesTheNewestOfTheRightProbe) {
    ASSERT_EQ(store.Add(Numbered(1), number), StoreStatus::kOk);
    ASSERT_EQ(store.Add(Numbered(2), number), StoreStatus::kOk);
    ASSERT_EQ(store.Add(Numbered(3, kAirProbe), number), StoreStatus::kOk);
    EXPECT_EQ(number, 3);
    EXPECT_EQ(Find(kLoadProbe).number, 2);
    EXPECT_EQ(Find(kLoadProbe).calibration, Numbered(2));
    EXPECT_EQ(Find(kAirProbe).number, 3);
    // A replacement probe has not been calibrated.
    EXPECT_EQ(Find(ProbeId{0x28, 0x09}).number, kNotCalibrated);
}

// A stored temperature names the calibration that corrected it, so old ones must stay readable.
TEST_F(CalibrationStoreTest, CC06_OldCalibrationsStayReadable) {
    ASSERT_EQ(store.Add(Numbered(1), number), StoreStatus::kOk);
    ASSERT_EQ(store.Add(Numbered(2), number), StoreStatus::kOk);
    StoredCalibration found;
    ASSERT_EQ(store.Get(1, found), StoreStatus::kOk);
    EXPECT_EQ(found.calibration, Numbered(1));
    for (const int absent : {0, 3, 65, 65535}) {
        EXPECT_EQ(store.Get(static_cast<std::uint16_t>(absent), found), StoreStatus::kNotFound);
    }
}

TEST_F(CalibrationStoreTest, CC01_RefusesACalibrationThatFailsItsCheck) {
    Calibration wrong = Numbered(1);
    wrong.points[0].reference = 5000;
    EXPECT_EQ(store.Add(wrong, number), StoreStatus::kRefused);
    EXPECT_EQ(Find(kLoadProbe).number, kNotCalibrated);
}

TEST_F(CalibrationStoreTest, CC05_FullStoreRefusesAndKeepsTheOldOnes) {
    for (int n = 1; n <= 64; ++n) {
        ASSERT_EQ(store.Add(Numbered(n), number), StoreStatus::kOk);
        ASSERT_EQ(number, n);
    }
    EXPECT_EQ(store.Add(Numbered(65), number), StoreStatus::kFull);
    EXPECT_EQ(Find(kLoadProbe).calibration, Numbered(64));
}

// Afterwards the device has the old calibration or the new one, never a mix.
TEST_F(CalibrationStoreTest, CC05_PowerCutAtEveryByte) {
    int kept_old = 0;
    int kept_new = 0;
    for (std::size_t bytes = 0; bytes <= kCalibrationSize; ++bytes) {
        for (std::uint32_t seed = 0; seed < 20; ++seed) {
            SimulatedFlash cut_flash(kSectorSize, seed);
            CalibrationStore before(cut_flash, HostSha256);
            ASSERT_EQ(before.Add(Numbered(1), number), StoreStatus::kOk);
            cut_flash.CutPowerAfter(bytes);
            EXPECT_THROW(before.Add(Numbered(2), number), PowerCut);
            cut_flash.RestorePower();

            CalibrationStore after(cut_flash, HostSha256);
            StoredCalibration found;
            ASSERT_EQ(after.Find(kLoadProbe, found), StoreStatus::kOk);
            if (found.number == 1) {
                ASSERT_EQ(found.calibration, Numbered(1));
                ++kept_old;
            } else {
                ASSERT_EQ(found.calibration, Numbered(2));
                ++kept_new;
            }
            ASSERT_EQ(after.Add(Numbered(3), number), StoreStatus::kOk);
            ASSERT_EQ(after.Find(kLoadProbe, found), StoreStatus::kOk);
            ASSERT_EQ(found.calibration, Numbered(3));
            ASSERT_EQ(found.number, number);
            ASSERT_EQ(cut_flash.IllegalWrites(), 0U);
        }
    }
    EXPECT_GT(kept_old, 0);
    EXPECT_GT(kept_new, 0);
}

TEST_F(CalibrationStoreTest, CC05_AnyChangedBitIsNoticed) {
    ASSERT_EQ(store.Add(Numbered(1), number), StoreStatus::kOk);
    ASSERT_EQ(store.Add(Numbered(2), number), StoreStatus::kOk);
    for (std::size_t bit = 0; bit < kCalibrationSize * 8; ++bit) {
        const std::size_t offset = kCalibrationSize + bit / 8;
        flash.FlipBit(offset, bit % 8);
        ASSERT_EQ(Find(kLoadProbe).number, 1) << "bit " << bit;
        StoredCalibration found;
        ASSERT_EQ(store.Get(2, found), StoreStatus::kNotFound) << "bit " << bit;
        flash.FlipBit(offset, bit % 8);
    }
    EXPECT_EQ(Find(kLoadProbe).number, 2);
}

TEST_F(CalibrationStoreTest, CC05_ReportsAWriteThatDidNotStick) {
    flash.CorruptNextWrite();
    EXPECT_EQ(store.Add(Numbered(1), number), StoreStatus::kNotVerified);
    EXPECT_EQ(Find(kLoadProbe).number, kNotCalibrated);
    ASSERT_EQ(store.Add(Numbered(1), number), StoreStatus::kOk);
    EXPECT_EQ(number, 2);
    EXPECT_EQ(flash.IllegalWrites(), 0U);
}

// An unreadable memory must not look like a probe that was never calibrated.
TEST_F(CalibrationStoreTest, HardwareErrorsAreReported) {
    ASSERT_EQ(store.Add(Numbered(1), number), StoreStatus::kOk);
    StoredCalibration found;
    flash.FailNextRead();
    EXPECT_EQ(store.Find(kLoadProbe, found), StoreStatus::kFlashError);
    flash.FailNextRead();
    EXPECT_EQ(store.Get(1, found), StoreStatus::kFlashError);
    flash.FailNextRead();
    EXPECT_EQ(store.Add(Numbered(2), number), StoreStatus::kFlashError);
    CalibrationStore unhashable(flash, FailingSha256);
    EXPECT_EQ(unhashable.Find(kLoadProbe, found), StoreStatus::kHashError);
    EXPECT_EQ(unhashable.Add(Numbered(2), number), StoreStatus::kHashError);
}

// Old calibrations must stay readable, so the layout may only change together with the version.
TEST_F(CalibrationStoreTest, CC06_LayoutIsFixed) {
    Calibration calibration = MakeCalibration(kLoadProbe);
    calibration.unix_seconds = 0x6B328D06;
    ASSERT_EQ(store.Add(calibration, number), StoreStatus::kOk);
    const std::array<std::uint8_t, 32> expected{
        0xCA, 0x01, 0x00, 0x00,                          // marker, version, spare
        0x06, 0x8D, 0x32, 0x6B,                          // time, lowest byte first
        0x28, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0xD0,  // probe
        0x40, 0xFC, 0x18, 0xFC,                          // shown -960, real -1000
        0xEE, 0x07, 0xD0, 0x07,                          // shown 2030, real 2000
        0xD8, 0x13, 0x88, 0x13,                          // shown 5080, real 5000
        0x00, 0x00, 0x00, 0x00};
    std::array<std::uint8_t, 32> stored{};
    ASSERT_TRUE(flash.Read(0, stored.data(), stored.size()));
    EXPECT_EQ(stored, expected);
}

}  // namespace
