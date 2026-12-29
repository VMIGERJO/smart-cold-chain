// Cold chain M7: a model that hangs stops the device once, not every minute (CC-08).
#include "cold_chain/guarded_predictor.hpp"

#include <gtest/gtest.h>

using namespace cold_chain;

namespace {

struct Hang {};

class FakeModel : public Predictor {
public:
    bool Predict(const History&, Forecast& out) override {
        ++calls;
        if (hangs) {
            throw Hang{};  // the only way out is a restart
        }
        out.fill(500);
        return works;
    }
    bool hangs = false;
    bool works = true;
    int calls = 0;
};

TEST(GuardedPredictor, PassesTheForecastOn) {
    FakeModel model;
    std::uint32_t note = 0x12345678;  // what happened to be in the memory
    GuardedPredictor guarded(model, note);
    Forecast forecast{};
    EXPECT_TRUE(guarded.Predict(History{}, forecast));
    EXPECT_EQ(forecast[0], 500);
    model.works = false;
    EXPECT_FALSE(guarded.Predict(History{}, forecast));
    EXPECT_FALSE(guarded.IsOff());
}

TEST(GuardedPredictor, CC08_StaysOffAfterAHangUntilThePowerWasAway) {
    FakeModel model;
    model.hangs = true;
    std::uint32_t note = 0;
    Forecast forecast{};
    {
        GuardedPredictor guarded(model, note);
        EXPECT_THROW(guarded.Predict(History{}, forecast), Hang);
    }
    for (int restart = 0; restart < 3; ++restart) {
        GuardedPredictor guarded(model, note);
        EXPECT_TRUE(guarded.IsOff());
        EXPECT_FALSE(guarded.Predict(History{}, forecast));
    }
    EXPECT_EQ(model.calls, 1);

    note = 0x9E3779B9;  // a power cut
    model.hangs = false;
    GuardedPredictor guarded(model, note);
    EXPECT_FALSE(guarded.IsOff());
    EXPECT_TRUE(guarded.Predict(History{}, forecast));
}

TEST(GuardedPredictor, CC08_ARestartForAnotherReasonLeavesTheModelOn) {
    FakeModel model;
    std::uint32_t note = 0;
    Forecast forecast{};
    GuardedPredictor(model, note).Predict(History{}, forecast);
    EXPECT_FALSE(GuardedPredictor(model, note).IsOff());
}

}  // namespace
