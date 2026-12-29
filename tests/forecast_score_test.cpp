// CC-07: the rules that judge a prediction. The straight line and the AI model get the same ones.
#include "forecast_score.hpp"

#include <gtest/gtest.h>

using namespace cold_chain;

namespace {

constexpr auto kWarm = Warning::kWarmSoon;
constexpr auto kCold = Warning::kColdSoon;

struct Spell {
    std::uint32_t from;
    std::uint32_t to;  // included
    Warning warning = kWarm;
};

std::vector<Warning> Trip(std::uint32_t minutes, const std::vector<Spell>& spells) {
    std::vector<Warning> warnings(minutes, Warning::kNone);
    for (const Spell& spell : spells) {
        for (std::uint32_t minute = spell.from; minute <= spell.to; ++minute) {
            warnings[minute - 1] = spell.warning;
        }
    }
    return warnings;
}

TEST(ForecastScore, CC07_AWarningHasToComeThirtyMinutesAhead) {
    const TripScore in_time = ScoreTrip(Trip(400, {{270, 400}}), 300, kWarm);
    EXPECT_TRUE(in_time.caught);
    EXPECT_EQ(in_time.ahead, 30U);
    EXPECT_EQ(in_time.false_warnings, 0U);
    const TripScore late = ScoreTrip(Trip(400, {{271, 400}}), 300, kWarm);
    EXPECT_FALSE(late.caught);
    EXPECT_EQ(late.ahead, 29U);
    EXPECT_EQ(late.false_warnings, 0U);
}

TEST(ForecastScore, CC07_AWarningHasToLastUntilTheBreach) {
    EXPECT_FALSE(ScoreTrip(Trip(400, {{200, 298}}), 300, kWarm).caught);
    EXPECT_FALSE(ScoreTrip(Trip(400, {{200, 280}, {290, 300}}), 300, kWarm).caught);
}

TEST(ForecastScore, CC07_AWarningForTheOtherLimitIsFalse) {
    const TripScore score = ScoreTrip(Trip(400, {{250, 400, kCold}}), 300, kWarm);
    EXPECT_FALSE(score.caught);
    EXPECT_EQ(score.false_warnings, 1U);
}

TEST(ForecastScore, CC07_AWarningTwoHoursAheadIsNotFalseButLongerIs) {
    EXPECT_EQ(ScoreTrip(Trip(400, {{180, 400}}), 300, kWarm).false_warnings, 0U);
    EXPECT_EQ(ScoreTrip(Trip(400, {{179, 400}}), 300, kWarm).false_warnings, 1U);
}

TEST(ForecastScore, CC07_WithoutABreachEveryWarningIsFalse) {
    const TripScore score = ScoreTrip(Trip(400, {{10, 20}, {30, 40}, {41, 50, kCold}}),
                                      std::nullopt, Warning::kNone);
    EXPECT_EQ(score.false_warnings, 3U);
    EXPECT_FALSE(score.caught);
    EXPECT_EQ(score.minutes, 400U);
}

TEST(ForecastScore, CC07_NothingCountsAfterTheBreach) {
    const TripScore score = ScoreTrip(Trip(400, {{260, 299}, {320, 330}}), 300, kWarm);
    EXPECT_TRUE(score.caught);
    EXPECT_EQ(score.false_warnings, 0U);
    EXPECT_EQ(score.minutes, 299U);
}

TEST(ForecastScore, CC07_CountsEarlyBreachesApart) {
    SetScore set;
    set.Add(ScoreTrip(Trip(100, {}), 30, kWarm));
    EXPECT_EQ(set.too_early, 1U);
    EXPECT_EQ(set.breaches, 0U);
    EXPECT_EQ(set.right, 0U);
    set.Add(ScoreTrip(Trip(100, {{1, 31}}), 31, kWarm));
    set.Add(ScoreTrip(Trip(100, {}), 31, kWarm));
    set.Add(ScoreTrip(Trip(1'380, {}), std::nullopt, Warning::kNone));
    set.Add(ScoreTrip(Trip(1'440, {{1, 5}, {9, 12}}), std::nullopt, Warning::kNone));
    EXPECT_EQ(set.trips, 5U);
    EXPECT_EQ(set.breaches, 2U);
    EXPECT_DOUBLE_EQ(set.Caught(), 0.5);
    EXPECT_EQ(set.right, 2U);
    EXPECT_EQ(set.false_warnings, 2U);
    EXPECT_EQ(set.trips_with_false_warning, 1U);
    EXPECT_DOUBLE_EQ(set.FalsePerDay(), 1.0);
}

// A prediction may only see the readings up to now.
TEST(ForecastScore, CC07_AForecastNeverSeesLaterReadings) {
    const PracticePlan plan = MakePlan(1, 1);
    std::vector<PracticeReading> readings = RunTrip(plan, 1);
    TrendPredictor trend;
    const auto whole = ForecastTrip(readings, trend);
    readings.resize(200);
    const auto part = ForecastTrip(readings, trend);
    ASSERT_EQ(part.size(), 200U);
    EXPECT_TRUE(std::equal(part.begin(), part.end(), whole.begin()));
}

}  // namespace
