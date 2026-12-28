// Makes the simulated trips that the prediction will practise on, one at a time for the page.
#include <cstdint>
#include <vector>

#include "practice_trip.hpp"

#define TO_PAGE(name) __attribute__((export_name(#name), used))

namespace {

PracticePlan plan;
std::vector<PracticeReading> readings;

}  // namespace

extern "C" {

// Returns the number of readings, one for each minute.
TO_PAGE(make_trip) std::uint32_t make_trip(std::uint32_t seed, std::uint32_t number) {
    plan = MakePlan(seed, number);
    readings = RunTrip(plan, seed);
    return static_cast<std::uint32_t>(readings.size());
}

// The index counts from 0.
TO_PAGE(load) int load(std::uint32_t index) { return readings[index].load.centi_celsius; }
TO_PAGE(load_status) int load_status(std::uint32_t index) {
    return static_cast<int>(readings[index].load.status);
}
TO_PAGE(alarm) int alarm(std::uint32_t index) { return static_cast<int>(readings[index].alarm); }
// In minutes since the start, or 0 for a trip that stays within its limits.
TO_PAGE(breach) std::uint32_t breach() { return FirstBreach(readings).value_or(0); }

TO_PAGE(set_of_trip) int set_of_trip() { return static_cast<int>(SetOf(plan.number)); }
TO_PAGE(profile) int profile() { return static_cast<int>(plan.profile); }
TO_PAGE(load_kg) double load_kg() { return plan.box.load_kg; }
TO_PAGE(ice_kg) double ice_kg() { return plan.box.ice_kg; }

}  // extern "C"
