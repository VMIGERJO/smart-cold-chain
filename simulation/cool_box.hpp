#pragma once

// A cool box as a handful of lumps, each with one temperature: the ice packs, the outside and the
// middle of the load, and the air between them. Heat flows from warm to cold through the walls,
// the lid and the air. The figures are estimates, and nothing here was measured on a real box.
// docs/heat-model.md explains the choices.
struct BoxSettings {
    double wall_w_per_k = 0.5;  // heat that leaks in, in watts for each °C of difference
    double lid_w_per_k = 4;     // on top of that while the lid is open
    double load_kg = 3;
    double load_celsius = 4;  // when the box is packed
    double ice_kg = 1.6;      // water in the packs, frozen or not. 0 for a box without packs
    double ice_celsius = 0;   // 0 for packs that just started to melt, below 0 from a freezer
};

class CoolBox {
public:
    // Throws std::invalid_argument for a box that cannot exist, or that is too small for the step.
    explicit CoolBox(const BoxSettings& settings);

    void AdvanceMinute(double outside_celsius, bool lid_open);

    // In the middle of the load, where the probe is.
    double Load() const { return middle_; }
    double LoadSurface() const { return surface_; }
    double Ice() const;
    // The part of the packs that is still frozen, from 0 to 1.
    double Frozen() const;

    // For checking the model: all heat stored in ice and load, and all heat that came in, in joules.
    double Stored() const;
    double CameIn() const { return came_in_; }

private:
    void Step(double outside, double wall);

    BoxSettings settings_;
    double ice_air_;
    double load_air_;
    double ice_load_;
    double load_inside_;
    double ice_heat_;  // joules for each kg, counted from ice at 0 °C
    double surface_;
    double middle_;
    double came_in_ = 0;
};
