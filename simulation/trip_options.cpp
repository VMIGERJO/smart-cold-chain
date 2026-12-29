#include "trip_options.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

using cold_chain::Line;
using cold_chain::Profile;

namespace {

std::pair<std::uint32_t, std::uint32_t> ReadPeriod(const std::string& text) {
    const std::size_t dash = text.find('-');
    if (dash == std::string::npos) {
        throw std::invalid_argument("not a period: " + text);
    }
    return {ReadNumber(text.substr(0, dash)), ReadNumber(text.substr(dash + 1))};
}

}  // namespace

std::uint32_t ReadNumber(const std::string& text) {
    std::size_t used = 0;
    const unsigned long value = std::stoul(text, &used);
    if (used != text.size() || value > UINT32_MAX) {
        throw std::invalid_argument("not a number: " + text);
    }
    return static_cast<std::uint32_t>(value);
}

bool During(const TripOptions::Periods& periods, std::uint32_t minute) {
    for (const auto& [from, to] : periods) {
        if (minute >= from && minute < to) {
            return true;
        }
    }
    return false;
}

const char* TripOptions::Usage() {
    return "[--profile 1|2|3] [--minutes N] [--seed N] [--start UNIX_SECONDS]\n"
           "                [--load CELSIUS] [--load-kg KG] [--ice CELSIUS] [--ice-kg KG]\n"
           "                [--air CELSIUS] [--trip-number N]\n"
           "                [--lid-open FROM-TO] [--out-of-reach FROM-TO] [--power-off FROM-TO]\n"
           "                [--probe-out FROM-TO] [--battery-low FROM-TO]\n"
           "Periods are in minutes from the start, and an option can be repeated.\n";
}

double TripOptions::Air(std::uint32_t minute) const { return air + std::sin(minute / 130.0); }

double TripOptions::Battery(std::uint32_t minute) const {
    return During(battery_low, minute) ? 4.2 : 5.15;
}

bool TripOptions::Read(const std::string& name, const std::string& value) {
    if (name == "--profile") {
        profile = static_cast<Profile>(ReadNumber(value));
    } else if (name == "--minutes") {
        minutes = ReadNumber(value);
    } else if (name == "--seed") {
        seed = ReadNumber(value);
    } else if (name == "--start") {
        start = ReadNumber(value);
    } else if (name == "--trip-number") {
        trip_number = ReadNumber(value);
    } else if (name == "--load") {
        box.load_celsius = std::stod(value);
    } else if (name == "--load-kg") {
        box.load_kg = std::stod(value);
    } else if (name == "--ice") {
        box.ice_celsius = std::stod(value);
    } else if (name == "--ice-kg") {
        box.ice_kg = std::stod(value);
    } else if (name == "--air") {
        air = std::stod(value);
    } else if (name == "--lid-open") {
        lid_open.push_back(ReadPeriod(value));
    } else if (name == "--out-of-reach") {
        out_of_reach.push_back(ReadPeriod(value));
    } else if (name == "--power-off") {
        power_off.push_back(ReadPeriod(value));
    } else if (name == "--probe-out") {
        probe_out.push_back(ReadPeriod(value));
    } else if (name == "--battery-low") {
        battery_low.push_back(ReadPeriod(value));
    } else {
        return false;
    }
    return true;
}

bool StandardStreams::Send(const Line& line) {
    std::cout.write(line.text.data(), static_cast<std::streamsize>(line.size)) << std::endl;
    return std::cout.good();
}

bool StandardStreams::Receive(Line& line, std::uint32_t) {
    std::string text;
    if (!std::getline(std::cin, text) || text.size() > line.text.size()) {
        return false;
    }
    line.size = text.copy(line.text.data(), text.size());
    return true;
}
