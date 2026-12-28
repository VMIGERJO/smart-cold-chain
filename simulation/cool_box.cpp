#include "cool_box.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {

constexpr double kStepSeconds = 5;
constexpr int kStepsPerMinute = 12;

// Joules for each kg, and for each °C where it applies. Ice and water are textbook values. The
// load is mostly water with some packaging.
constexpr double kIceHeat = 2'100;
constexpr double kWaterHeat = 4'186;
constexpr double kMeltHeat = 334'000;
constexpr double kLoadHeat = 3'500;

// The probe is in the middle, which holds most of the load.
constexpr double kSurfaceShare = 0.2;

bool Within(double value, double low, double high) { return value >= low && value <= high; }

}  // namespace

CoolBox::CoolBox(const BoxSettings& settings)
    : settings_(settings),
      // Packs are flat, so twice the weight has twice the surface. A load grows in all directions.
      ice_air_(1.1 * settings.ice_kg),
      load_air_(0.8 * std::cbrt(settings.load_kg * settings.load_kg)),
      // The packs touch a small part of the load, through its cardboard.
      ice_load_(settings.ice_kg > 0 ? 0.2 * load_air_ : 0),
      load_inside_(1.5 * std::cbrt(settings.load_kg)),
      ice_heat_(settings.ice_celsius <= 0 ? settings.ice_celsius * kIceHeat
                                          : kMeltHeat + settings.ice_celsius * kWaterHeat),
      surface_(settings.load_celsius),
      middle_(settings.load_celsius) {
    const bool possible = Within(settings.wall_w_per_k, 0.01, 10) &&
                          Within(settings.lid_w_per_k, 0, 20) &&
                          Within(settings.load_kg, 0.2, 100) &&
                          (settings.ice_kg == 0 || Within(settings.ice_kg, 0.2, 100)) &&
                          Within(settings.load_celsius, -50, 60) &&
                          Within(settings.ice_celsius, -50, 60);
    if (!possible) {
        throw std::invalid_argument("this cool box cannot be simulated");
    }
}

double CoolBox::Ice() const {
    if (ice_heat_ < 0) {
        return ice_heat_ / kIceHeat;
    }
    return std::max(0.0, ice_heat_ - kMeltHeat) / kWaterHeat;
}

double CoolBox::Frozen() const {
    return settings_.ice_kg > 0 ? std::clamp(1 - ice_heat_ / kMeltHeat, 0.0, 1.0) : 0;
}

double CoolBox::Stored() const {
    const double load = kSurfaceShare * surface_ + (1 - kSurfaceShare) * middle_;
    return settings_.ice_kg * ice_heat_ + settings_.load_kg * kLoadHeat * load;
}

void CoolBox::AdvanceMinute(double outside_celsius, bool lid_open) {
    const double wall = settings_.wall_w_per_k + (lid_open ? settings_.lid_w_per_k : 0);
    for (int step = 0; step < kStepsPerMinute; ++step) {
        Step(outside_celsius, wall);
    }
}

void CoolBox::Step(double outside, double wall) {
    const double ice = Ice();
    // The air weighs so little that it holds almost no heat. What flows in flows out at once.
    const double air = (wall * outside + ice_air_ * ice + load_air_ * surface_) /
                       (wall + ice_air_ + load_air_);
    const double to_ice = ice_air_ * (air - ice) + ice_load_ * (surface_ - ice);
    const double to_middle = load_inside_ * (surface_ - middle_);
    const double to_surface =
        load_air_ * (air - surface_) - ice_load_ * (surface_ - ice) - to_middle;

    const double load_heat = settings_.load_kg * kLoadHeat;
    if (settings_.ice_kg > 0) {
        ice_heat_ += to_ice * kStepSeconds / settings_.ice_kg;
    }
    surface_ += to_surface * kStepSeconds / (kSurfaceShare * load_heat);
    middle_ += to_middle * kStepSeconds / ((1 - kSurfaceShare) * load_heat);
    came_in_ += wall * (outside - air) * kStepSeconds;
}
