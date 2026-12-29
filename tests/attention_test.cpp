// Cold chain M7: the button, and the rhythm of the buzzer and the light (CC-10).
#include "cold_chain/attention.hpp"

#include <gtest/gtest.h>

#include <random>
#include <vector>

using namespace cold_chain;

namespace {

// Polls a pin every 5 ms and keeps the presses.
class Finger {
public:
    explicit Finger(std::uint32_t start = 0) : now_(start) {}
    void Hold(bool down, std::uint32_t ms) {
        for (std::uint32_t i = 0; i < ms; i += 5, now_ += 5) {
            const Press press = button_.Update(down, now_);
            if (press != Press::kNone) {
                presses.push_back(press);
            }
        }
    }
    std::vector<Press> presses;

private:
    Button button_;
    std::uint32_t now_;
};

TEST(Button, CC10_TellsShortFromLong) {
    Finger finger;
    finger.Hold(false, 100);
    finger.Hold(true, 100);
    EXPECT_TRUE(finger.presses.empty()) << "not let go yet";
    finger.Hold(false, 100);
    EXPECT_EQ(finger.presses, std::vector<Press>{Press::kShort});
    finger.Hold(true, 1'900);
    EXPECT_EQ(finger.presses.size(), 1U);
    finger.Hold(true, 200);
    EXPECT_EQ(finger.presses, (std::vector<Press>{Press::kShort, Press::kLong}));
    finger.Hold(true, 9'000);
    finger.Hold(false, 100);
    EXPECT_EQ(finger.presses.size(), 2U) << "one press counts once";
}

TEST(Button, CC10_ABouncingContactIsOnePress) {
    std::mt19937 random(1);
    Finger finger;
    const auto bounce = [&] {
        for (int i = 0; i < 5; ++i) {
            finger.Hold(random() % 2 == 0, 5);
        }
    };
    for (std::size_t press = 1; press <= 200; ++press) {
        bounce();
        finger.Hold(true, 100);
        bounce();
        finger.Hold(false, 100);
        ASSERT_EQ(finger.presses.size(), press);
        ASSERT_EQ(finger.presses.back(), Press::kShort);
    }
}

TEST(Button, IgnoresASpark) {
    Finger finger;
    for (int i = 0; i < 50; ++i) {
        finger.Hold(true, 20);
        finger.Hold(false, 60);
    }
    EXPECT_TRUE(finger.presses.empty());
}

TEST(Button, WorksWhenTheCounterStartsAgain) {
    Finger finger(UINT32_MAX - 1'000);
    finger.Hold(true, 2'500);
    EXPECT_EQ(finger.presses, std::vector<Press>{Press::kLong});
}

TEST(AlarmPins, CC10_TheBuzzerModuleSoundsWhileItsPinIsLow) {
    EXPECT_EQ(BuzzerLevel(PinsAt({true, true, ""}, 0)), 0);
    EXPECT_EQ(BuzzerLevel(PinsAt({}, 0)), 1);
    EXPECT_EQ(BuzzerLevel(AlarmPins{}), 1) << "silent from the start";
}

TEST(AlarmPins, CC10_SoundAndLightGoOnAndOff) {
    const Signals alarm{true, true, "TOO WARM"};
    EXPECT_EQ(PinsAt(alarm, 0), (AlarmPins{true, true}));
    EXPECT_EQ(PinsAt(alarm, 499), (AlarmPins{true, true}));
    EXPECT_EQ(PinsAt(alarm, 500), (AlarmPins{false, false}));
    EXPECT_EQ(PinsAt(alarm, 1'000), (AlarmPins{true, true}));
    EXPECT_EQ(PinsAt({false, true, ""}, 0), (AlarmPins{false, true})) << "someone has seen it";
    EXPECT_EQ(PinsAt({}, 0), (AlarmPins{false, false}));
}

}  // namespace
