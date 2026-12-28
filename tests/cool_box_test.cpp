// The heat model, checked against calculations by hand and the conservation of energy.
#include "cool_box.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <stdexcept>

namespace {

int MinutesUntil(CoolBox& box, double celsius, double outside, bool lid_open = false) {
    int minutes = 0;
    while (box.Load() < celsius && minutes < 100'000) {
        box.AdvanceMinute(outside, lid_open);
        ++minutes;
    }
    return minutes;
}

int MinutesUntil8(const BoxSettings& settings, double outside = 25, bool lid_open = false) {
    CoolBox box(settings);
    return MinutesUntil(box, 8, outside, lid_open);
}

TEST(CoolBoxTest, NoHeatAppearsOrDisappears) {
    for (const double ice_celsius : {-18.0, 0.0, 12.0}) {
        BoxSettings settings;
        settings.ice_celsius = ice_celsius;
        CoolBox box(settings);
        const double before = box.Stored();
        for (int minute = 0; minute < 3'000; ++minute) {
            box.AdvanceMinute(30, minute % 500 < 20);
            // A joule of rounding, on hundreds of thousands.
            ASSERT_NEAR(box.Stored() - before, box.CameIn(), 1) << "minute " << minute;
        }
        EXPECT_GT(box.CameIn(), 300'000);
    }
}

TEST(CoolBoxTest, NothingChangesWhenEverythingIsEquallyWarm) {
    BoxSettings settings;
    settings.load_celsius = 21;
    settings.ice_celsius = 21;
    CoolBox box(settings);
    for (int minute = 0; minute < 1'000; ++minute) {
        box.AdvanceMinute(21, minute % 2 == 0);
    }
    EXPECT_NEAR(box.Load(), 21, 1e-6);
    EXPECT_NEAR(box.Ice(), 21, 1e-6);
}

TEST(CoolBoxTest, MeltingIceHoldsTheLoadAtTheCalculatedTemperature) {
    BoxSettings settings;
    settings.ice_kg = 10;
    settings.load_kg = 1;
    CoolBox box(settings);
    for (int minute = 0; minute < 2'000; ++minute) {
        box.AdvanceMinute(25, false);
    }
    EXPECT_GT(box.Frozen(), 0);
    EXPECT_EQ(box.Ice(), 0);
    // Heat into the air: 0.5 W/K from 25 °C. Out of it: 11 W/K to the ice, and 0.8 W/K to the load,
    // which passes it on through its 0.16 W/K contact with the ice. In series that is 0.1333 W/K.
    const double air = 0.5 * 25 / (0.5 + 11 + 0.8 * 0.16 / 0.96);
    EXPECT_NEAR(box.Load(), air * 0.8 / 0.96, 0.001);
}

TEST(CoolBoxTest, MeltingTakesTheHeatFromTheTextbook) {
    BoxSettings settings;
    settings.load_kg = 0.2;  // so light that its own heat hardly counts
    CoolBox box(settings);
    EXPECT_EQ(box.Frozen(), 1);
    double frozen = 1;
    while (box.Frozen() > 0) {
        box.AdvanceMinute(25, false);
        ASSERT_LE(box.Frozen(), frozen);
        frozen = box.Frozen();
    }
    EXPECT_NEAR(box.CameIn(), 1.6 * 334'000, 5'000);
}

TEST(CoolBoxTest, PacksFromTheFreezerStartColder) {
    BoxSettings settings;
    const double melting = CoolBox(settings).Stored();
    settings.ice_celsius = -18;
    const CoolBox box(settings);
    EXPECT_DOUBLE_EQ(box.Ice(), -18);
    EXPECT_EQ(box.Frozen(), 1);
    EXPECT_NEAR(melting - box.Stored(), 1.6 * 18 * 2'100, 0.001);
}

// The probe is in the middle, so the outside of the load can already be too warm.
TEST(CoolBoxTest, TheMiddleOfTheLoadFollowsLate) {
    CoolBox box(BoxSettings{});
    for (int minute = 0; minute < 60; ++minute) {
        box.AdvanceMinute(25, true);
    }
    EXPECT_GT(box.LoadSurface(), box.Load() + 2);
}

TEST(CoolBoxTest, WithoutIceTheLoadFollowsTheOutsideAlongAnExponentialCurve) {
    BoxSettings settings;
    settings.ice_kg = 0;
    settings.load_kg = 1;
    settings.wall_w_per_k = 0.05;  // so slow that the inside of the load is equally warm
    settings.load_celsius = 4;
    CoolBox box(settings);
    const double conductance = 1 / (1 / 0.05 + 1 / 0.8);
    const double seconds = 3'500 / conductance;
    const double minutes = std::floor(seconds / 60);
    for (int minute = 0; minute < minutes; ++minute) {
        box.AdvanceMinute(24, false);
    }
    EXPECT_NEAR(box.Load(), 24 - 20 / std::exp(1.0), 0.3);
}

TEST(CoolBoxTest, WarmsUpSoonerWithLessIceThinnerWallsAnOpenLidOrMoreHeat) {
    const BoxSettings normal;
    const int minutes = MinutesUntil8(normal);
    BoxSettings changed = normal;
    changed.ice_kg = 2 * normal.ice_kg;
    EXPECT_GT(MinutesUntil8(changed), 1.5 * minutes);
    changed = normal;
    changed.wall_w_per_k = 2 * normal.wall_w_per_k;
    EXPECT_LT(MinutesUntil8(changed), 0.7 * minutes);
    EXPECT_LT(MinutesUntil8(normal, 25, true), 0.4 * minutes);
    EXPECT_LT(MinutesUntil8(normal, 35), 0.9 * minutes);
}

TEST(CoolBoxTest, AHeavierLoadChangesMoreSlowly) {
    BoxSettings light;
    light.ice_kg = 0;
    light.load_kg = 1;
    BoxSettings heavy = light;
    heavy.load_kg = 6;
    EXPECT_GT(MinutesUntil8(heavy), 2 * MinutesUntil8(light));
}

TEST(CoolBoxTest, PacksStraightFromTheFreezerMakeTheLoadTooCold) {
    BoxSettings settings;
    settings.ice_celsius = -18;
    settings.ice_kg = 2.4;
    CoolBox box(settings);
    double coldest = box.Load();
    for (int minute = 0; minute < 600; ++minute) {
        box.AdvanceMinute(20, false);
        coldest = std::fmin(coldest, box.Load());
    }
    EXPECT_LT(coldest, 2);
}

// WHO lists carrier E004-094 with a cold life of 33 h 18: the time until its load reaches 10 °C at
// 43 °C outside. It has four packs of 0.4 litre and 42 mm of polyurethane. Its loaded and empty
// weights leave about 1.5 kg for the load. The leak follows from its sizes, with 0.023 W/mK for
// the foam: 0.023 / 0.042 * 0.40 m². Only the order of size can be compared, because the listing
// does not say how the inside is built.
TEST(CoolBoxTest, ComesNearTheColdLifeOfAListedCarrier) {
    BoxSettings settings;
    settings.wall_w_per_k = 0.22;
    settings.load_kg = 1.5;
    settings.load_celsius = 4;
    settings.ice_celsius = -20;
    CoolBox box(settings);
    const double hours = MinutesUntil(box, 10, 43) / 60.0;
    RecordProperty("hours", std::to_string(hours));
    EXPECT_GT(hours, 33.3 / 2);
    EXPECT_LT(hours, 33.3 * 2);
}

TEST(CoolBoxTest, RefusesABoxThatCannotExist) {
    const auto with = [](double BoxSettings::* field, double value) {
        BoxSettings settings;
        settings.*field = value;
        return settings;
    };
    EXPECT_THROW(CoolBox(with(&BoxSettings::load_kg, 0)), std::invalid_argument);
    EXPECT_THROW(CoolBox(with(&BoxSettings::ice_kg, -1)), std::invalid_argument);
    EXPECT_THROW(CoolBox(with(&BoxSettings::ice_kg, 0.01)), std::invalid_argument);
    EXPECT_THROW(CoolBox(with(&BoxSettings::wall_w_per_k, 0)), std::invalid_argument);
    EXPECT_THROW(CoolBox(with(&BoxSettings::load_celsius, std::nan(""))), std::invalid_argument);
    EXPECT_NO_THROW(CoolBox(with(&BoxSettings::ice_kg, 0)));
}

// The smallest load and packs that are allowed react fastest, so they are the first to go wrong.
TEST(CoolBoxTest, TheSmallestBoxStaysStable) {
    BoxSettings settings;
    settings.load_kg = 0.2;
    settings.ice_kg = 0.2;
    settings.ice_celsius = -20;
    settings.lid_w_per_k = 20;
    CoolBox box(settings);
    for (int minute = 0; minute < 3'000; ++minute) {
        box.AdvanceMinute(30, true);
        ASSERT_GE(box.Load(), -20);
        ASSERT_LE(box.Load(), 30);
    }
    EXPECT_NEAR(box.Load(), 30, 0.1);
}

}  // namespace
