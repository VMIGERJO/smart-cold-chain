// Cold chain M6: what a forecast is made from, the straight line, and when to warn.
#include "cold_chain/forecast.hpp"

#include <gtest/gtest.h>

#include <cmath>

using namespace cold_chain;

namespace {

SensorReading Good(double celsius) {
    return {static_cast<std::int16_t>(std::lround(celsius * 100)), SensorStatus::kOk};
}
const SensorReading kFailed{1'234, SensorStatus::kChecksumError};

// One reading a minute, and `load` gives the temperature for each.
template <typename Load>
History Minutes(int minutes, Load load, double air = 20) {
    History history;
    for (int i = 0; i < minutes; ++i) {
        history.Add(static_cast<std::uint32_t>(600 + 60 * i), Good(load(i)), Good(air));
    }
    return history;
}

TEST(History, CC07_NewestReadingHasAgeZero) {
    History history;
    EXPECT_EQ(history.Load(0), History::kNone);
    history.Add(60, Good(4), Good(20));
    history.Add(120, Good(5), kFailed);
    EXPECT_EQ(history.Size(), 2U);
    EXPECT_EQ(history.Load(0), 500);
    EXPECT_EQ(history.Load(1), 400);
    EXPECT_EQ(history.Load(2), History::kNone);
    EXPECT_EQ(history.Air(0), History::kNone);
    EXPECT_EQ(history.Air(1), 2'000);
}

TEST(History, CC07_KeepsTwoHours) {
    const History history = Minutes(300, [](int i) { return i / 100.0; });
    EXPECT_EQ(history.Size(), History::kMinutes);
    EXPECT_EQ(history.Load(0), 299);
    EXPECT_EQ(history.Load(120), 179);
    EXPECT_EQ(history.Load(121), History::kNone);
}

TEST(History, CC07_AGapStaysEmpty) {
    History history;
    history.Add(60, Good(4), Good(20));
    history.Add(60 * 121, Good(5), Good(20));
    EXPECT_EQ(history.Size(), 121U);
    EXPECT_EQ(history.Load(119), History::kNone);
    EXPECT_EQ(history.Load(120), 400);
    history.Add(60 * 242, Good(6), Good(20));
    EXPECT_EQ(history.Size(), 1U) << "everything before the gap is too old";
}

TEST(History, CC07_ForgetsReadingsWhenTheClockGoesBack) {
    for (const std::uint32_t second : {0U, 599U, 600U}) {
        History history;
        history.Add(600, Good(4), Good(20));
        history.Add(second, Good(5), Good(20));
        EXPECT_EQ(history.Size(), 1U) << second;
        EXPECT_EQ(history.Load(0), 500);
    }
}

TEST(TrendPredictor, CC07_ContinuesAStraightLine) {
    TrendPredictor trend;
    Forecast forecast{};
    ASSERT_TRUE(trend.Predict(Minutes(200, [](int i) { return i * 0.02; }), forecast));
    EXPECT_EQ(forecast, (Forecast{428, 458, 488, 518}));
}

TEST(TrendPredictor, CC07_UsesOnlyTheChosenMinutes) {
    TrendPredictor trend(10);
    Forecast forecast{};
    // Flat, and then 0.1 °C a minute for the last ten.
    ASSERT_TRUE(trend.Predict(Minutes(60, [](int i) { return i < 50 ? 4 : 4 + (i - 50) * 0.1; }),
                              forecast));
    EXPECT_EQ(forecast, (Forecast{640, 790, 940, 1'090}));
}

TEST(TrendPredictor, CC07_SkipsFailedReadingsAndNeedsFive) {
    TrendPredictor trend;
    Forecast forecast{};
    History history;
    for (std::uint32_t i = 1; i <= 9; ++i) {
        EXPECT_FALSE(trend.Predict(history, forecast));
        history.Add(60 * i, i % 2 == 0 ? kFailed : Good(i), Good(20));
    }
    ASSERT_TRUE(trend.Predict(history, forecast));
    EXPECT_EQ(forecast, (Forecast{2'400, 3'900, 5'400, 6'900}));
}

TEST(TrendPredictor, CC07_AWildLineStaysWithinTheNumbers) {
    TrendPredictor trend(5);
    Forecast forecast{};
    ASSERT_TRUE(trend.Predict(Minutes(5, [](int i) { return i * 30; }), forecast));
    EXPECT_EQ(forecast[3], 30'000);
}

TEST(ModelInputs, CC07_GivesDifferencesWithNow) {
    ModelInputs inputs;
    // 0.01 °C a minute, up to 5 °C.
    ASSERT_TRUE(MakeModelInputs(Minutes(121, [](int i) { return 3.8 + i * 0.01; }), inputs));
    EXPECT_NEAR(inputs[0], 4.99, 1e-4);   // ages 0 to 2
    EXPECT_NEAR(inputs[1], 15.01, 1e-4);  // air above the load
    EXPECT_NEAR(inputs[2], -0.03, 1e-4);  // ages 3 to 5
    EXPECT_NEAR(inputs[3], 15.04, 1e-4);
    EXPECT_NEAR(inputs[16], -1.04, 1e-4);  // ages 90 to 120
    EXPECT_NEAR(inputs[17], 16.05, 1e-4);
}

TEST(ModelInputs, CC07_WithoutOlderReadingsNothingSeemsToChange) {
    ModelInputs inputs;
    ASSERT_TRUE(MakeModelInputs(Minutes(5, [](int) { return 5; }), inputs));
    for (std::size_t i = 2; i < kModelInputs; i += 2) {
        EXPECT_FLOAT_EQ(inputs[i], 0);
        EXPECT_FLOAT_EQ(inputs[i + 1], 15);
    }
}

TEST(ModelInputs, CC07_NeedsFiveMinutesAndAFreshReading) {
    ModelInputs inputs;
    EXPECT_FALSE(MakeModelInputs(Minutes(4, [](int) { return 5; }), inputs));
    History history = Minutes(60, [](int) { return 5; });
    std::uint32_t second = 600 + 59 * 60;
    history.Add(second += 60, kFailed, Good(20));
    history.Add(second += 60, kFailed, Good(20));
    EXPECT_TRUE(MakeModelInputs(history, inputs));
    history.Add(second += 60, kFailed, Good(20));
    EXPECT_FALSE(MakeModelInputs(history, inputs));
}

TEST(ModelInputs, CC07_ABrokenAirProbeGivesNumbers) {
    History history;
    for (std::uint32_t i = 1; i <= 121; ++i) {
        history.Add(60 * i, Good(5), kFailed);
    }
    ModelInputs inputs;
    ASSERT_TRUE(MakeModelInputs(history, inputs));
    EXPECT_FLOAT_EQ(inputs[1], 0);
    EXPECT_FLOAT_EQ(inputs[17], 0);
}

class WarnerTest : public ::testing::Test {
protected:
    Warning After(int minutes, const Forecast& forecast) {
        for (int i = 0; i < minutes; ++i) {
            warner.Update(&forecast);
        }
        return warner.Current();
    }
    static constexpr Forecast kFine{500, 500, 500, 500};
    static constexpr Forecast kWarm{500, 600, 700, 801};
    static constexpr Forecast kCold{500, 400, 300, 199};
    ForecastWarner warner{Limits{200, 800}, {}};
};

TEST_F(WarnerTest, CC07_WarnsAfterThreeForecastsInARow) {
    EXPECT_EQ(After(2, kWarm), Warning::kNone);
    EXPECT_EQ(After(1, kFine), Warning::kNone);
    EXPECT_EQ(After(2, kWarm), Warning::kNone);
    EXPECT_EQ(After(1, kWarm), Warning::kWarmSoon);
    EXPECT_EQ(After(2, kCold), Warning::kWarmSoon);
    EXPECT_EQ(After(1, kCold), Warning::kColdSoon);
}

TEST_F(WarnerTest, CC07_ForecastsThatDisagreeGiveNoWarning) {
    After(2, kWarm);
    EXPECT_EQ(After(1, kCold), Warning::kNone);
    EXPECT_EQ(After(1, kWarm), Warning::kNone);
}

TEST_F(WarnerTest, CC07_StopsAfterFifteenGoodForecasts) {
    After(3, kWarm);
    EXPECT_EQ(After(14, kFine), Warning::kWarmSoon);
    EXPECT_EQ(After(1, kWarm), Warning::kWarmSoon);
    EXPECT_EQ(After(14, kFine), Warning::kWarmSoon);
    EXPECT_EQ(After(1, kFine), Warning::kNone);
}

TEST_F(WarnerTest, CC07_TheLimitsThemselvesAreAllowed) {
    EXPECT_EQ(After(9, {200, 800, 200, 800}), Warning::kNone);
}

TEST_F(WarnerTest, CC07_TheFirstLimitCounts) {
    EXPECT_EQ(After(3, {500, 100, 500, 900}), Warning::kColdSoon);
}

TEST_F(WarnerTest, CC07_AMarginMovesBothLimits) {
    ForecastWarner::Settings settings;
    settings.margin = 10;
    warner = ForecastWarner(Limits{200, 800}, settings);
    EXPECT_EQ(After(9, {190, 190, 190, 810}), Warning::kNone);
    EXPECT_EQ(After(3, {500, 500, 500, 811}), Warning::kWarmSoon);
    EXPECT_EQ(After(3, {500, 500, 500, 189}), Warning::kColdSoon);
}

TEST_F(WarnerTest, CC08_WithoutAForecastTheWarningEnds) {
    After(3, kWarm);
    for (int i = 0; i < 14; ++i) {
        EXPECT_EQ(warner.Update(nullptr), Warning::kWarmSoon);
    }
    EXPECT_EQ(warner.Update(nullptr), Warning::kNone);
}

}  // namespace
