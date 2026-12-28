// CC-09: the airtime of one radio stays within the duty cycle.
#include "cold_chain/duty_cycle.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <random>

#include "simulated_radio.hpp"

using namespace cold_chain;

namespace {

constexpr std::uint64_t kSecond = 1'000'000;
constexpr std::uint64_t kHour = 3600 * kSecond;
constexpr std::uint64_t kAllowed = 36 * kSecond;  // 1% of an hour

TEST(DutyCycle, CC09_StartsWithNothing) {
    DutyCycle duty_cycle(kDutyCyclePermille, 5 * kHour);
    EXPECT_FALSE(duty_cycle.Take(1, 5 * kHour));
    // 0.75% of 100 seconds.
    EXPECT_EQ(duty_cycle.SavedMicros(5 * kHour + 100 * kSecond), 750'000U);
    EXPECT_FALSE(duty_cycle.Take(750'001, 5 * kHour + 100 * kSecond));
    EXPECT_TRUE(duty_cycle.Take(750'000, 5 * kHour + 100 * kSecond));
    EXPECT_FALSE(duty_cycle.Take(1, 5 * kHour + 100 * kSecond));
}

TEST(DutyCycle, CC09_SavesAtMostAQuarter) {
    DutyCycle duty_cycle(kDutyCyclePermille, 0);
    EXPECT_EQ(duty_cycle.SavedMicros(1000 * kHour), kAllowed / 4);
}

TEST(DutyCycle, CC09_AClockThatGoesBackEarnsNothing) {
    DutyCycle duty_cycle(kDutyCyclePermille, kHour);
    EXPECT_EQ(duty_cycle.SavedMicros(0), 0U);
}

// Sends as much as it may, with messages of random length, random waits and random restarts, and
// checks every possible hour.
TEST(DutyCycle, CC09_NoHourGoesOverTheLimit) {
    LoraSettings lora;
    std::uint64_t busiest = 0;
    for (std::uint32_t seed = 0; seed < 50; ++seed) {
        std::mt19937 random(seed);
        SimulatedAir air(lora, seed);
        std::optional<DutyCycle> duty_cycle(std::in_place, kDutyCyclePermille, 0U);
        while (air.NowMicros() < 12 * kHour) {
            Message message;
            message.size = 1 + random() % kMaxMessageSize;
            if (duty_cycle->Take(AirtimeMicros(lora, message.size), air.NowMicros())) {
                air.Send(SimulatedAir::kDevice, message);
            } else {
                air.Advance(random() % 10 * kSecond);
            }
            if (random() % 500 == 0) {
                air.Advance(random() % 3 * kHour);
            }
            if (random() % 200 == 0) {
                duty_cycle.emplace(kDutyCyclePermille, air.NowMicros());
            }
        }
        ASSERT_LE(air.BusiestHour(SimulatedAir::kDevice), kAllowed) << "seed " << seed;
        busiest = std::max(busiest, air.BusiestHour(SimulatedAir::kDevice));
    }
    // The limit is really reached, so this test would notice a limit that is too loose.
    EXPECT_GT(busiest, kAllowed * 95 / 100);
}

// Remembers nothing, and restarts every few seconds.
TEST(DutyCycle, CC09_ConstantRestartsDoNotGetRoundTheLimit) {
    LoraSettings lora;
    SimulatedAir air(lora, 1);
    Message message;
    message.size = 9;
    while (air.NowMicros() < 5 * kHour) {
        DutyCycle duty_cycle(kDutyCyclePermille, air.NowMicros());
        for (int second = 0; second < 25; ++second) {
            air.Advance(kSecond);
            if (duty_cycle.Take(AirtimeMicros(lora, message.size), air.NowMicros())) {
                air.Send(SimulatedAir::kDevice, message);
            }
        }
    }
    EXPECT_GT(air.Transmissions().size(), 100U);
    EXPECT_LE(air.BusiestHour(SimulatedAir::kDevice), kAllowed);
}

}  // namespace
