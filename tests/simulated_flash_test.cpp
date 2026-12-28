// The power-cut results are only worth something if the simulator behaves like flash.
#include "simulated_flash.hpp"

#include <array>

#include <gtest/gtest.h>

using cold_chain::kSectorSize;

TEST(SimulatedFlash, WriteOnlyClearsBitsAndEraseSetsThem) {
    SimulatedFlash flash(kSectorSize, 1);
    const std::uint8_t first = 0xF0;
    const std::uint8_t second = 0x3C;
    std::uint8_t cell = 0;
    ASSERT_TRUE(flash.Write(5, &first, 1));
    EXPECT_EQ(flash.IllegalWrites(), 0U);
    ASSERT_TRUE(flash.Write(5, &second, 1));
    ASSERT_TRUE(flash.Read(5, &cell, 1));
    EXPECT_EQ(cell, 0x30);
    EXPECT_EQ(flash.IllegalWrites(), 1U);
    ASSERT_TRUE(flash.EraseSector(0));
    ASSERT_TRUE(flash.Read(5, &cell, 1));
    EXPECT_EQ(cell, 0xFF);
}

TEST(SimulatedFlash, PowerCutLeavesAWriteHalfDone) {
    SimulatedFlash flash(kSectorSize, 1);
    std::array<std::uint8_t, 64> data{};
    flash.CutPowerAfter(10);
    EXPECT_THROW(flash.Write(0, data.data(), data.size()), PowerCut);
    EXPECT_THROW(flash.Read(0, data.data(), 1), std::logic_error);
    flash.RestorePower();
    std::array<std::uint8_t, 64> stored{};
    ASSERT_TRUE(flash.Read(0, stored.data(), stored.size()));
    for (std::size_t i = 0; i < 10; ++i) {
        EXPECT_EQ(stored[i], 0U);
    }
    EXPECT_NE(stored, data);
}
