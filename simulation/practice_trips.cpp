// Writes simulated cool-box trips as CSV files, to train and test the prediction of M6 with.
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "practice_files.hpp"
#include "practice_trip.hpp"

namespace {

constexpr char kUsage[] = "cold_chain_practice_trips FOLDER [--trips N] [--seed N]\n";

std::uint32_t Number(const std::string& text) {
    std::size_t used = 0;
    const unsigned long value = std::stoul(text, &used);
    if (used != text.size() || value > UINT32_MAX) {
        throw std::invalid_argument("not a number: " + text);
    }
    return static_cast<std::uint32_t>(value);
}

void Run(const std::vector<std::string>& arguments) {
    if (arguments.empty() || arguments.size() % 2 == 0) {
        throw std::invalid_argument("a folder is needed, and a value for every option");
    }
    std::uint32_t trips = 1'000;
    std::uint32_t seed = 1;
    for (std::size_t i = 1; i < arguments.size(); i += 2) {
        if (arguments[i] == "--trips") {
            trips = Number(arguments[i + 1]);
        } else if (arguments[i] == "--seed") {
            seed = Number(arguments[i + 1]);
        } else {
            throw std::invalid_argument("unknown option " + arguments[i]);
        }
    }

    const std::vector<SetSummary> sets = WriteTrips(arguments[0], seed, trips);
    std::cout << "SIMULATED trips from a heat model, not measured on a real cool box.\n"
              << "Set           Trips  Readings  Too cold  Too warm  In first 30 min\n";
    for (std::size_t i = 0; i < sets.size(); ++i) {
        const SetSummary& set = sets[i];
        std::cout << std::left << std::setw(12) << NameOf(static_cast<PracticeSet>(i)) << std::right
                  << std::setw(7) << set.trips << std::setw(10) << set.readings << std::setw(10)
                  << set.too_cold << std::setw(10) << set.too_warm << std::setw(17) << set.early
                  << '\n';
    }
}

}  // namespace

int main(int count, char** values) {
    try {
        Run({values + 1, values + count});
        return 0;
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << '\n' << kUsage;
        return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
