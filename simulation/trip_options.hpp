#pragma once

#include <cstdint>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

#include "cold_chain/alarm.hpp"
#include "cold_chain/host_records.hpp"
#include "cool_box.hpp"

// What happens during a simulated trip, as given on the command line. Minutes count from the start.
struct TripOptions {
    using Periods = std::vector<std::pair<std::uint32_t, std::uint32_t>>;  // from, and up to

    cold_chain::Profile profile = cold_chain::Profile::kCold;
    std::uint32_t minutes = 480;
    std::uint32_t seed = 1;
    std::uint32_t start = 1'800'000'000;
    std::uint32_t trip_number = 1;
    BoxSettings box;
    double air = 21;
    Periods lid_open;
    Periods out_of_reach;
    Periods power_off;
    Periods probe_out;
    Periods battery_low;

    // Returns false for an option that is not about the trip.
    bool Read(const std::string& name, const std::string& value);
    static const char* Usage();

    // The temperature around the box.
    double Air(std::uint32_t minute) const;
    // The voltage of the battery pack.
    double Battery(std::uint32_t minute) const;
};

bool During(const TripOptions::Periods& periods, std::uint32_t minute);

// Throws std::invalid_argument if this is not a whole number.
std::uint32_t ReadNumber(const std::string& text);

// The cable between a gateway board and a computer, over standard input and output. It waits as long
// as it takes, so that a slow computer gives the same trip as a fast one.
class StandardStreams : public cold_chain::LineChannel {
public:
    bool Send(const cold_chain::Line& line) override;
    bool Receive(cold_chain::Line& line, std::uint32_t) override;
};
