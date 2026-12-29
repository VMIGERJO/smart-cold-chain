// The lid switch (CC-06): every opening ends up in a record.
#include "cold_chain/lid.hpp"

#include <gtest/gtest.h>

#include <random>

using namespace cold_chain;

namespace {

// Looks at the pin every 50 ms, as the signals task does.
class Hinge {
public:
    explicit Hinge(std::uint32_t start = 0) : now_(start) {}
    void Hold(bool contact, std::uint32_t ms) {
        for (std::uint32_t i = 0; i < ms; i += 50, now_ += 50) {
            lid.Update(contact, now_);
        }
    }
    LidWatch lid;

private:
    std::uint32_t now_;
};

TEST(Lid, CC06_IsUnknownUntilTheSwitchWasSeen) {
    Hinge hinge;
    EXPECT_EQ(hinge.lid.Take(), Lid::kUnknown);
    hinge.Hold(true, 100);
    EXPECT_EQ(hinge.lid.Take(), Lid::kUnknown);
    hinge.Hold(true, 200);
    EXPECT_EQ(hinge.lid.Take(), Lid::kClosed);
}

TEST(Lid, CC06_AnOpeningBetweenTwoReadingsCountsOnce) {
    Hinge hinge;
    hinge.Hold(true, 1'000);
    hinge.Hold(false, 1'000);
    EXPECT_TRUE(hinge.lid.IsOpen());
    hinge.Hold(true, 1'000);
    EXPECT_FALSE(hinge.lid.IsOpen());
    EXPECT_EQ(hinge.lid.Take(), Lid::kOpened);
    EXPECT_EQ(hinge.lid.Take(), Lid::kClosed);
}

TEST(Lid, CC06_ALidThatStaysOpenIsInEveryReading) {
    Hinge hinge;
    for (int minute = 0; minute < 3; ++minute) {
        hinge.Hold(false, 60'000);
        EXPECT_EQ(hinge.lid.Take(), Lid::kOpened);
    }
    EXPECT_EQ(hinge.lid.Take(), Lid::kOpened) << "also right after the last one";
}

TEST(Lid, ABumpOnTheRoadIsNotAnOpening) {
    std::mt19937 random(1);
    std::uniform_int_distribution<std::uint32_t> bounce(1, 3);
    std::uniform_int_distribution<std::uint32_t> rest(1, 20);
    Hinge hinge;
    hinge.Hold(true, 1'000);
    for (int bump = 0; bump < 500; ++bump) {
        hinge.Hold(false, 50 * bounce(random));
        hinge.Hold(true, 50 * rest(random));
    }
    EXPECT_EQ(hinge.lid.Take(), Lid::kClosed);
}

TEST(Lid, WorksWhenTheMillisecondsStartAgain) {
    Hinge hinge(UINT32_MAX - 100);
    hinge.Hold(false, 1'000);
    EXPECT_EQ(hinge.lid.Take(), Lid::kOpened);
}

}  // namespace
