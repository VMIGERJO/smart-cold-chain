// The radio key in flash (CC-05): a session is never used twice, whatever happens to the power.
#include "cold_chain/radio_keys.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <set>

#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

constexpr std::size_t kSlot = 64;

class RadioKeysTest : public ::testing::Test {
protected:
    RadioKeys Restart() {
        flash.RestorePower();
        RadioKeys keys(flash, HostSha256);
        EXPECT_TRUE(keys.Load());
        return keys;
    }
    bool Holds(const RadioKey& key) {
        std::vector<std::uint8_t> bytes(flash.Size());
        EXPECT_TRUE(flash.Read(0, bytes.data(), bytes.size()));
        return std::search(bytes.begin(), bytes.end(), key.begin(), key.end()) != bytes.end();
    }
    SimulatedFlash flash{2 * kSectorSize, 1};
};

TEST_F(RadioKeysTest, ANewBoardHasNoKey) {
    RadioKeys keys = Restart();
    EXPECT_FALSE(keys.HasKey());
    std::uint32_t session = 0;
    EXPECT_FALSE(keys.NextSession(session));
    EXPECT_FALSE(keys.Store({1, 1}));
}

TEST_F(RadioKeysTest, KeepsTheKeyAndCountsTheSessions) {
    ASSERT_TRUE(Restart().Change(TestKey(1), false));
    for (std::uint32_t start = 1; start <= 300; ++start) {  // more than twice around
        RadioKeys keys = Restart();
        ASSERT_TRUE(keys.HasKey());
        ASSERT_EQ(keys.Key(), TestKey(1));
        std::uint32_t session = 0;
        ASSERT_TRUE(keys.NextSession(session));
        ASSERT_EQ(session, start);
    }
    EXPECT_EQ(flash.IllegalWrites(), 0U);
}

TEST_F(RadioKeysTest, TheGatewayKeepsItsLastNumber) {
    ASSERT_TRUE(Restart().Change(TestKey(1), true));
    for (std::uint32_t i = 1; i <= 300; ++i) {
        ASSERT_TRUE(Restart().Store({i / 7, i}));
        ASSERT_EQ(Restart().Stored(), (MessageNumber{i / 7, i}));
    }
}

TEST_F(RadioKeysTest, ANewKeyWipesTheOldOne) {
    RadioKeys keys = Restart();
    ASSERT_TRUE(keys.Change(TestKey(1), false));
    std::uint32_t session = 0;
    for (int i = 0; i < 100; ++i) {
        ASSERT_TRUE(keys.NextSession(session));
    }
    EXPECT_TRUE(Holds(TestKey(1)));
    ASSERT_TRUE(keys.Change(TestKey(2), false));
    EXPECT_FALSE(Holds(TestKey(1)));
    RadioKeys restarted = Restart();
    EXPECT_EQ(restarted.Key(), TestKey(2));
    ASSERT_TRUE(restarted.NextSession(session));
    EXPECT_EQ(session, 101U) << "the logger goes on counting";
    ASSERT_TRUE(restarted.Change(TestKey(3), true));
    EXPECT_EQ(Restart().Stored(), MessageNumber{}) << "a gateway starts again";
    EXPECT_EQ(flash.IllegalWrites(), 0U);
}

TEST_F(RadioKeysTest, TheSameKeyAgainChangesNothing) {
    RadioKeys keys = Restart();
    ASSERT_TRUE(keys.Change(TestKey(1), true));
    ASSERT_TRUE(keys.Store({4, 5}));
    ASSERT_TRUE(keys.Change(TestKey(1), true));
    EXPECT_EQ(Restart().Stored(), (MessageNumber{4, 5}));
}

// Cuts the power at every moment of storing a session, and then again at random moments.
TEST_F(RadioKeysTest, CC05_NoSessionTwiceAfterPowerCuts) {
    ASSERT_TRUE(Restart().Change(TestKey(1), false));
    std::mt19937 random(1);
    std::set<std::uint32_t> used;
    for (std::size_t cut = 0; cut < 3'000; ++cut) {
        RadioKeys keys = Restart();
        ASSERT_TRUE(keys.HasKey());
        flash.CutPowerAfter(cut <= kSlot ? cut : random() % 100);
        std::uint32_t session = 0;
        try {
            if (keys.NextSession(session)) {
                ASSERT_TRUE(used.insert(session).second) << session;
            }
        } catch (const PowerCut&) {
        }
    }
    EXPECT_GT(used.size(), 500U);
    EXPECT_EQ(flash.IllegalWrites(), 0U);
}

// The slot that holds the newest session gets damaged afterwards, so its number can't be read.
TEST_F(RadioKeysTest, CC05_NoSessionTwiceAfterDamage) {
    ASSERT_TRUE(Restart().Change(TestKey(1), false));
    std::set<std::uint32_t> used;
    for (std::size_t start = 1; start < 60; ++start) {
        std::uint32_t session = 0;
        ASSERT_TRUE(Restart().NextSession(session));
        ASSERT_TRUE(used.insert(session).second) << session;
        if (start % 3 != 0) {
            flash.FlipBit(start * kSlot + start % kSlot, 3);
        }
    }
}

TEST_F(RadioKeysTest, AFailedWriteGivesNoSession) {
    RadioKeys keys = Restart();
    ASSERT_TRUE(keys.Change(TestKey(1), false));
    std::uint32_t first = 0;
    std::uint32_t second = 0;
    flash.CorruptNextWrite();
    EXPECT_FALSE(keys.NextSession(first));
    EXPECT_TRUE(keys.HasKey());
    EXPECT_TRUE(keys.NextSession(second));
    EXPECT_GE(second, 1U);
    flash.FailNextRead();
    RadioKeys unread(flash, HostSha256);
    EXPECT_FALSE(unread.Load());
    EXPECT_FALSE(unread.HasKey());
}

}  // namespace
