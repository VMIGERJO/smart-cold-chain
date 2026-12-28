#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

struct SetSummary {
    std::uint32_t trips = 0;
    std::uint32_t readings = 0;
    std::uint32_t too_cold = 0;
    std::uint32_t too_warm = 0;
    std::uint32_t early = 0;  // breaches in the first 30 minutes, too soon to predict that far ahead
};

// Writes one CSV file for each set, and one with the plans. Returns a summary in the order of
// PracticeSet. Throws std::runtime_error if a file cannot be written.
std::vector<SetSummary> WriteTrips(const std::filesystem::path& folder, std::uint32_t seed,
                                   std::uint32_t trips);
