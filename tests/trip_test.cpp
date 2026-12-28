#include "cold_chain/trip.hpp"

#include <gtest/gtest.h>

#include "sha256_host.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

Trip Example() {
    Trip trip = MakeTrip(Profile::kRedCells);
    trip.number = 0x01020304;
    trip.unix_seconds = 0x6B328D06;
    trip.limits = {-150, 600};
    trip.interval_seconds = 300;
    return trip;
}

TEST(Trip, CC06_KeepsEveryField) {
    Trip decoded;
    ASSERT_TRUE(DecodeTrip(EncodeTrip(Example()), decoded));
    EXPECT_EQ(decoded, Example());
    Trip other = Example();
    other.simulated = false;
    ASSERT_TRUE(DecodeTrip(EncodeTrip(other), decoded));
    EXPECT_EQ(decoded, other);
}

// The gateway reads the same bytes in Python, so the layout may only change with the version.
TEST(Trip, CC06_LayoutIsFixed) {
    const TripBytes expected{
        0x7C, 0x01, 0x03, 0x02,                          // marker, version, flags, profile
        0x04, 0x03, 0x02, 0x01,                          // number, lowest byte first
        0x06, 0x8D, 0x32, 0x6B,                          // time
        0x01, 0x00, 0x00, 0x00, 0x00, 0x30, 0xDE, 0x00,  // device
        0x6A, 0xFF, 0x58, 0x02,                          // limits: -150 and 600
        0x2C, 0x01, 0x00, 0x00,                          // interval, spare
        0x00, 0x00, 0x00, 0x00};
    EXPECT_EQ(EncodeTrip(Example()), expected);
}

TEST(Trip, RefusesOtherVersionsAndProfiles) {
    Trip decoded;
    for (const std::size_t offset : {0U, 1U, 3U}) {
        TripBytes bytes = EncodeTrip(Example());
        bytes[offset] = 9;
        EXPECT_FALSE(DecodeTrip(bytes, decoded)) << offset;
    }
}

TEST(Trip, CC05_HashDependsOnNumberAndLimits) {
    Digest hash{};
    Digest other_hash{};
    ASSERT_TRUE(HashTrip(Example(), HostSha256, hash));
    Trip other = Example();
    ++other.number;
    ASSERT_TRUE(HashTrip(other, HostSha256, other_hash));
    EXPECT_NE(hash, other_hash);
    other = Example();
    ++other.limits.high;
    ASSERT_TRUE(HashTrip(other, HostSha256, other_hash));
    EXPECT_NE(hash, other_hash);
}

}  // namespace
