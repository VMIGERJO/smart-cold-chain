#include "practice_files.hpp"

#include <array>
#include <fstream>
#include <stdexcept>
#include <string>

#include "practice_trip.hpp"

using namespace cold_chain;

namespace {

constexpr std::uint32_t kLeadMinutes = 30;
constexpr std::size_t kSets = 4;

const char* NameOf(Alarm alarm) {
    switch (alarm) {
        case Alarm::kNone:
            return "";
        case Alarm::kTooCold:
            return "too_cold";
        case Alarm::kTooWarm:
            return "too_warm";
        case Alarm::kNoReading:
            return "no_reading";
    }
    return "";
}

const char* NameOf(Profile profile) {
    switch (profile) {
        case Profile::kCold:
            return "cold";
        case Profile::kRedCells:
            return "red_cells";
        case Profile::kPlatelets:
            return "platelets";
    }
    return "";
}

std::ofstream Open(const std::filesystem::path& path) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot write " + path.string());
    }
    return file;
}

void Close(std::ofstream& file) {
    file.close();
    if (!file) {
        throw std::runtime_error("the files were not written completely");
    }
}

// A failed reading has no temperature, so its field stays empty.
void WriteReading(std::ostream& out, const SensorReading& reading) {
    if (reading.status == SensorStatus::kOk) {
        out << reading.centi_celsius;
    }
    out << ',' << static_cast<int>(reading.status);
}

}  // namespace

std::vector<SetSummary> WriteTrips(const std::filesystem::path& folder, std::uint32_t seed,
                                   std::uint32_t trips) {
    std::filesystem::create_directories(folder);
    std::array<std::ofstream, kSets> files;
    for (std::size_t i = 0; i < kSets; ++i) {
        const std::string name = NameOf(static_cast<PracticeSet>(i));
        files[i] = Open(folder / ("simulated-" + name + ".csv"));
        files[i] << "trip,minute,load,load_status,air,air_status,alarm\n";
    }
    std::ofstream plans = Open(folder / "simulated-trips.csv");
    plans << "trip,set,seed,minutes,profile,low,high,load_kg,load_start,ice_kg,ice_start,"
             "wall_w_per_k,lid_w_per_k,lid_open_minutes,breach,breach_minute\n";

    std::vector<SetSummary> summaries(kSets);
    for (std::uint32_t number = 1; number <= trips; ++number) {
        const PracticePlan plan = MakePlan(seed, number);
        const std::vector<PracticeReading> readings = RunTrip(plan, seed);
        const auto set = static_cast<std::size_t>(SetOf(number));
        for (std::size_t i = 0; i < readings.size(); ++i) {
            files[set] << number << ',' << i + 1 << ',';
            WriteReading(files[set], readings[i].load);
            files[set] << ',';
            WriteReading(files[set], readings[i].air);
            files[set] << ',' << static_cast<int>(readings[i].alarm) << '\n';
        }

        SetSummary& summary = summaries[set];
        ++summary.trips;
        summary.readings += static_cast<std::uint32_t>(readings.size());
        const std::optional<std::uint32_t> breach = FirstBreach(readings);
        const Alarm kind = breach ? readings[*breach - 1].alarm : Alarm::kNone;
        summary.too_cold += kind == Alarm::kTooCold ? 1U : 0U;
        summary.too_warm += kind == Alarm::kTooWarm ? 1U : 0U;
        summary.early += breach && *breach <= kLeadMinutes ? 1U : 0U;

        std::uint32_t lid_open_minutes = 0;
        for (std::uint32_t minute = 1; minute <= plan.minutes; ++minute) {
            lid_open_minutes += plan.LidOpen(minute) ? 1U : 0U;
        }
        Limits limits;
        FindLimits(plan.profile, limits);
        const BoxSettings& box = plan.box;
        plans << number << ',' << NameOf(SetOf(number)) << ',' << seed << ',' << plan.minutes << ','
              << NameOf(plan.profile) << ',' << limits.low << ',' << limits.high << ','
              << box.load_kg << ',' << box.load_celsius << ',' << box.ice_kg << ','
              << box.ice_celsius << ',' << box.wall_w_per_k << ',' << box.lid_w_per_k << ','
              << lid_open_minutes << ',' << NameOf(kind) << ',';
        if (breach) {
            plans << *breach;
        }
        plans << '\n';
    }
    for (std::ofstream& file : files) {
        Close(file);
    }
    Close(plans);
    return summaries;
}
