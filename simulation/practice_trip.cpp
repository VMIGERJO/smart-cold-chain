#include "practice_trip.hpp"

#include <cmath>
#include <random>
#include <stdexcept>

#include "cold_chain/ds18b20.hpp"
#include "simulated_probes.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

constexpr double kDayMinutes = 1'440;
constexpr double kPackKg = 0.4;
// How fast the air probe follows a change, such as when the box is carried indoors.
constexpr double kAirDelayMinutes = 8;
constexpr double kNoiseCelsius = 0.03;

// The standard library's distributions give other numbers with another compiler. The generator
// itself does not.
class Random {
public:
    Random(std::uint32_t seed, std::uint32_t number, std::uint32_t purpose) {
        std::seed_seq sequence{seed, number, purpose};
        engine_.seed(sequence);
    }
    double Between(double low, double high) {
        return low + (high - low) * (static_cast<double>(engine_()) / 4294967296.0);
    }
    // Both ends included.
    std::uint32_t Whole(std::uint32_t low, std::uint32_t high) {
        return low + static_cast<std::uint32_t>(Between(0, high - low + 1.0));
    }
    bool Chance(double part) { return Between(0, 1) < part; }

private:
    std::mt19937 engine_;
};

constexpr std::uint32_t kForPlan = 1;
constexpr std::uint32_t kForProbes = 2;

MinutePeriod Somewhere(Random& random, std::uint32_t minutes, std::uint32_t shortest,
                       std::uint32_t longest) {
    const std::uint32_t from = random.Whole(1, minutes);
    return {from, from + random.Whole(shortest, longest)};
}

Profile PickProfile(Random& random) {
    const double pick = random.Between(0, 1);
    if (pick < 0.6) {
        return Profile::kCold;
    }
    return pick < 0.8 ? Profile::kRedCells : Profile::kPlatelets;
}

BoxSettings PickBox(Random& random, Profile profile, bool other_box) {
    BoxSettings box;
    box.wall_w_per_k = other_box ? random.Between(1.2, 2.0) : random.Between(0.3, 0.9);
    box.load_kg = other_box ? random.Between(10, 15) : random.Between(0.5, 8);
    box.lid_w_per_k = random.Between(2.5, 6);
    if (profile == Profile::kPlatelets) {
        // Packs of water at room temperature, which only slow the change down.
        box.load_celsius = random.Between(21, 23);
        box.ice_kg = kPackKg * random.Whole(0, 8);
        box.ice_celsius = random.Between(20, 24);
        return box;
    }
    box.load_celsius = profile == Profile::kCold ? random.Between(3, 7) : random.Between(3, 5);
    box.ice_kg = kPackKg * random.Whole(1, 6);
    box.ice_celsius = random.Chance(0.2) ? random.Between(-20, -3) : 0;
    return box;
}

}  // namespace

const char* NameOf(PracticeSet set) {
    switch (set) {
        case PracticeSet::kTrain:
            return "train";
        case PracticeSet::kValidation:
            return "validation";
        case PracticeSet::kTest:
            return "test";
        case PracticeSet::kOtherBoxes:
            return "other-boxes";
    }
    return "";
}

PracticeSet SetOf(std::uint32_t number) {
    const std::uint32_t place = number % 20;
    if (place < 12) {
        return PracticeSet::kTrain;
    }
    if (place < 15) {
        return PracticeSet::kValidation;
    }
    return place < 18 ? PracticeSet::kTest : PracticeSet::kOtherBoxes;
}

bool PracticePlan::LidOpen(std::uint32_t minute) const {
    for (const MinutePeriod& period : lid_open) {
        if (period.Has(minute)) {
            return true;
        }
    }
    return false;
}

double PracticePlan::OutsideTarget(std::uint32_t minute) const {
    for (const IndoorStay& stay : indoors) {
        if (stay.when.Has(minute)) {
            return stay.celsius;
        }
    }
    constexpr double kTurn = 6.283185307179586;
    return day_mean + day_swing * std::cos(kTurn * (minute - warmest_minute) / kDayMinutes);
}

PracticePlan MakePlan(std::uint32_t seed, std::uint32_t number) {
    Random random(seed, number, kForPlan);
    PracticePlan plan;
    plan.number = number;
    plan.minutes = random.Whole(6 * 60, 30 * 60);
    plan.profile = PickProfile(random);
    plan.box = PickBox(random, plan.profile, SetOf(number) == PracticeSet::kOtherBoxes);
    plan.day_mean = random.Between(plan.profile == Profile::kPlatelets ? 12 : 0, 32);
    plan.day_swing = random.Between(1, 7);
    plan.warmest_minute = random.Between(0, kDayMinutes);

    const std::uint32_t stays = random.Whole(0, 4);
    for (std::uint32_t i = 0; i < stays; ++i) {
        plan.indoors.push_back({Somewhere(random, plan.minutes, 20, 360), random.Between(17, 25)});
    }
    const std::uint32_t openings = random.Whole(0, 6);
    for (std::uint32_t i = 0; i < openings; ++i) {
        plan.lid_open.push_back(Somewhere(random, plan.minutes, 1, 12));
    }
    if (random.Chance(0.15)) {
        // Someone forgets to close it.
        plan.lid_open.push_back(Somewhere(random, plan.minutes, 30, 240));
    }
    plan.load_error = random.Between(-0.2, 0.2);
    plan.air_error = random.Between(-0.5, 0.5);
    plan.damaged_answers = random.Chance(0.2) ? random.Between(0.001, 0.02) : 0;
    return plan;
}

std::vector<PracticeReading> RunTrip(const PracticePlan& plan, std::uint32_t seed) {
    Limits limits;
    if (!FindLimits(plan.profile, limits)) {
        throw std::invalid_argument("no such profile");
    }
    Random random(seed, plan.number, kForProbes);
    SimulatedProbes probes(random.Whole(0, 1'000'000));
    probes.Add(kLoadProbe, 0);
    probes.Add(kAirProbe, 0);
    probes.SetError(kLoadProbe, {plan.load_error, 0, 0});
    probes.SetError(kAirProbe, {plan.air_error, 0, 0});
    Ds18b20 load_probe(probes, kLoadProbe);
    Ds18b20 air_probe(probes, kAirProbe);
    AlarmMonitor alarm(limits);

    CoolBox box(plan.box);
    double outside = plan.OutsideTarget(0);
    std::vector<PracticeReading> readings;
    readings.reserve(plan.minutes);
    for (std::uint32_t minute = 1; minute <= plan.minutes; ++minute) {
        outside += (plan.OutsideTarget(minute) - outside) / kAirDelayMinutes;
        box.AdvanceMinute(outside, plan.LidOpen(minute));
        const auto noise = [&random] { return random.Between(-kNoiseCelsius, kNoiseCelsius); };
        probes.SetTemperature(kLoadProbe, box.Load() + noise());
        probes.SetTemperature(kAirProbe, outside + noise());
        if (random.Chance(plan.damaged_answers)) {
            probes.CorruptNextResults(3);
        }
        Reading measured;
        MeasureTemperatures(load_probe, air_probe, probes, measured);
        readings.push_back({measured.load, measured.air, alarm.Update(measured.load)});
    }
    return readings;
}

std::optional<std::uint32_t> FirstBreach(const std::vector<PracticeReading>& readings) {
    for (std::size_t i = 0; i < readings.size(); ++i) {
        if (readings[i].alarm == Alarm::kTooCold || readings[i].alarm == Alarm::kTooWarm) {
            return static_cast<std::uint32_t>(i + 1);
        }
    }
    return std::nullopt;
}
