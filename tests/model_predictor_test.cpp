// CC-07 and CC-08: the trained model, and what happens when it is damaged.
#include "cold_chain/model_predictor.hpp"

#include <gtest/gtest.h>

#include <cstring>
#include <memory>
#include <vector>

#include "forecast_score.hpp"
#include "sha256_host.hpp"

using namespace cold_chain;

namespace {

// A copy that a test can damage, at an address the model runtime accepts.
class Copy {
public:
    Copy() : bytes_(kForecastModel.size + 16) {
        void* start = bytes_.data();
        std::size_t space = bytes_.size();
        data_ = static_cast<std::uint8_t*>(std::align(16, kForecastModel.size, start, space));
        std::memcpy(data_, kForecastModel.data, kForecastModel.size);
    }
    std::uint8_t& operator[](std::size_t i) { return data_[i]; }
    ModelBytes Bytes(std::size_t size = kForecastModel.size) const { return {data_, size, kForecastModel.sha256}; }

private:
    std::vector<std::uint8_t> bytes_;
    std::uint8_t* data_ = nullptr;
};

History Steady() {
    History history;
    for (std::uint32_t i = 1; i <= 121; ++i) {
        history.Add(60 * i, {500, SensorStatus::kOk}, {500, SensorStatus::kOk});
    }
    return history;
}

TEST(ModelPredictor, CC07_LoadsAndFitsInItsMemory) {
    ModelPredictor model(HostSha256);
    ASSERT_TRUE(model.Ready());
    EXPECT_GT(model.MemoryUsed(), 0U);
    EXPECT_LE(model.MemoryUsed(), 3U * 1024) << "leave some room";
}

TEST(ModelPredictor, CC07_HasNoForecastWithoutReadings) {
    ModelPredictor model(HostSha256);
    Forecast forecast{1, 2, 3, 4};
    EXPECT_FALSE(model.Predict(History{}, forecast));
    EXPECT_EQ(forecast, (Forecast{1, 2, 3, 4}));
}

TEST(ModelPredictor, CC07_ForecastsAreCloserThanTheStraightLine) {
    ModelPredictor model(HostSha256);
    TrendPredictor trend;
    double model_error = 0;
    double trend_error = 0;
    for (std::uint32_t number = 1; number <= 100; ++number) {
        if (SetOf(number) != PracticeSet::kValidation) {
            continue;
        }
        const auto readings = RunTrip(MakePlan(1, number), 1);
        const auto from_model = ForecastTrip(readings, model);
        const auto from_trend = ForecastTrip(readings, trend);
        for (std::size_t i = 0; i + 60 < readings.size(); ++i) {
            const SensorReading& later = readings[i + 60].load;
            if (from_model[i] && from_trend[i] && later.status == SensorStatus::kOk) {
                model_error += std::abs((*from_model[i])[3] - later.centi_celsius);
                trend_error += std::abs((*from_trend[i])[3] - later.centi_celsius);
            }
        }
    }
    EXPECT_LT(model_error, 0.8 * trend_error);
}

TEST(ModelPredictor, CC08_RefusesAModelThatIsNotThere) {
    const Copy copy;
    Forecast forecast{};
    for (const ModelBytes& bytes : {ModelBytes{}, copy.Bytes(0), copy.Bytes(20),
                                    copy.Bytes(kForecastModel.size / 2)}) {
        ModelPredictor model(HostSha256, bytes);
        EXPECT_FALSE(model.Ready());
        EXPECT_EQ(model.MemoryUsed(), 0U);
        EXPECT_FALSE(model.Predict(Steady(), forecast));
    }
}

// A damaged model once made the interpreter read outside its memory, which would stop the device.
TEST(ModelPredictor, CC08_RefusesDamageToAnyByte) {
    Copy copy;
    for (std::size_t i = 0; i < kForecastModel.size; ++i) {
        copy[i] = static_cast<std::uint8_t>(~copy[i]);
        ASSERT_FALSE(ModelPredictor(HostSha256, copy.Bytes()).Ready()) << "byte " << i;
        copy[i] = static_cast<std::uint8_t>(~copy[i]);
    }
    EXPECT_TRUE(ModelPredictor(HostSha256, copy.Bytes()).Ready());
}

TEST(ModelPredictor, CC08_RefusesAModelWhenItCannotBeChecked) {
    const Sha256 broken = [](const std::uint8_t*, std::size_t, Digest& out) {
        out = kForecastModel.sha256;
        return false;
    };
    EXPECT_FALSE(ModelPredictor(broken).Ready());
}

}  // namespace
