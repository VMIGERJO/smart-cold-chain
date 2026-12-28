#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "cold_chain/alarm.hpp"
#include "cold_chain/record.hpp"
#include "cool_box.hpp"

// Simulated trips to train and test a prediction with. They come from the heat model, so a good
// result on them says nothing yet about a real cool box.

// A trip belongs to one set as a whole. Minutes of one trip look alike, so a model that trained on
// a part of a trip would get an easy test on the rest.
enum class PracticeSet {
    kTrain,
    kValidation,  // for choosing between models
    kTest,        // only for the final result
    kOtherBoxes,  // a test with thinner walls and heavier loads than in the other sets
};

const char* NameOf(PracticeSet set);

// Depends on the number alone, so a trip stays in its set when more trips are made.
PracticeSet SetOf(std::uint32_t number);

// In minutes since the start. `to` is no longer part of it.
struct MinutePeriod {
    std::uint32_t from = 0;
    std::uint32_t to = 0;

    bool Has(std::uint32_t minute) const { return minute >= from && minute < to; }
};

struct IndoorStay {
    MinutePeriod when;
    double celsius = 0;
};

// Everything that is decided before a trip starts. The device knows only the profile.
struct PracticePlan {
    std::uint32_t number = 0;
    std::uint32_t minutes = 0;
    cold_chain::Profile profile = cold_chain::Profile::kCold;
    BoxSettings box;
    // Outside: a daily rise and fall, except while the box is indoors.
    double day_mean = 0;
    double day_swing = 0;
    double warmest_minute = 0;
    std::vector<IndoorStay> indoors;
    std::vector<MinutePeriod> lid_open;
    // How far the probes are off, and how often an answer is damaged.
    double load_error = 0;
    double air_error = 0;
    double damaged_answers = 0;

    bool LidOpen(std::uint32_t minute) const;
    // What the outside air moves towards. It takes some minutes to follow.
    double OutsideTarget(std::uint32_t minute) const;
};

// The same plan for the same seed and number, on every computer.
PracticePlan MakePlan(std::uint32_t seed, std::uint32_t number);

// What the device would store in one minute. The minutes count from 1.
struct PracticeReading {
    cold_chain::SensorReading load;
    cold_chain::SensorReading air;
    cold_chain::Alarm alarm = cold_chain::Alarm::kNone;
};

// Runs the heat model, and measures it with the probe driver and the alarm of the device.
std::vector<PracticeReading> RunTrip(const PracticePlan& plan, std::uint32_t seed);

// The first minute with a temperature outside the limits. Failed readings don't count.
std::optional<std::uint32_t> FirstBreach(const std::vector<PracticeReading>& readings);
