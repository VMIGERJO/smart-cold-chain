// CC-09: how long a message is on the air.
#include "cold_chain/lora.hpp"

#include <gtest/gtest.h>

using namespace cold_chain;

namespace {

std::uint32_t At(std::uint8_t spreading_factor, std::size_t size) {
    LoraSettings settings;
    settings.spreading_factor = spreading_factor;
    return AirtimeMicros(settings, size);
}

// Worked out separately, in floating point, from the formula in the datasheet.
TEST(Lora, CC09_AirtimeMatchesTheFormula) {
    EXPECT_EQ(At(7, 51), 102'656U);
    EXPECT_EQ(At(9, 9), 144'384U);
    EXPECT_EQ(At(9, 35), 246'784U);
    EXPECT_EQ(At(9, 161), 820'224U);
    EXPECT_EQ(At(10, 51), 616'448U);
}

// From spreading factor 11, a symbol is so slow that the radio puts less data in each.
TEST(Lora, CC09_AirtimeOfSlowSymbols) {
    EXPECT_EQ(At(11, 51), 1'314'816U);
    EXPECT_EQ(At(12, 51), 2'465'792U);
    EXPECT_EQ(At(12, 187), 6'889'472U);
}

TEST(Lora, CC09_AirtimeRoundsUp) {
    LoraSettings settings;
    settings.spreading_factor = 7;
    settings.bandwidth_hz = 500'000;
    EXPECT_EQ(AirtimeMicros(settings, 51), 25'664U);
    settings.bandwidth_hz = 300'000;  // not a real setting: 42773.33
    EXPECT_EQ(AirtimeMicros(settings, 51), 42'774U);
}

}  // namespace
