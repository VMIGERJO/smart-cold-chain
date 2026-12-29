// One trip of a simulated cool box: the real device and gateway code, on simulated parts.
//
// The gateway side talks over standard input and output, in the same lines that a gateway board
// would use over its USB cable. See HostRecords.
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "cold_chain/host_records.hpp"
#include "cold_chain/logger.hpp"
#include "cold_chain/model_predictor.hpp"
#include "cool_box.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_probes.hpp"
#include "simulated_radio.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

constexpr char kUsage[] =
    "cold_chain_trip [--profile 1|2|3] [--minutes N] [--seed N] [--start UNIX_SECONDS]\n"
    "                [--load CELSIUS] [--load-kg KG] [--ice CELSIUS] [--ice-kg KG]\n"
    "                [--air CELSIUS] [--trip-number N]\n"
    "                [--lid-open FROM-TO] [--out-of-reach FROM-TO] [--power-off FROM-TO]\n"
    "                [--probe-out FROM-TO]\n"
    "Periods are in minutes from the start, and an option can be repeated.\n";

struct Period {
    std::uint32_t from = 0;
    std::uint32_t to = 0;
};
using Periods = std::vector<Period>;

bool During(const Periods& periods, std::uint32_t minute) {
    for (const Period& period : periods) {
        if (minute >= period.from && minute < period.to) {
            return true;
        }
    }
    return false;
}

struct Options {
    Profile profile = Profile::kCold;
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
};

std::uint32_t Number(const std::string& text) {
    std::size_t used = 0;
    const unsigned long value = std::stoul(text, &used);
    if (used != text.size() || value > UINT32_MAX) {
        throw std::invalid_argument("not a number: " + text);
    }
    return static_cast<std::uint32_t>(value);
}

Period ReadPeriod(const std::string& text) {
    const std::size_t dash = text.find('-');
    if (dash == std::string::npos) {
        throw std::invalid_argument("not a period: " + text);
    }
    return {Number(text.substr(0, dash)), Number(text.substr(dash + 1))};
}

Options Read(const std::vector<std::string>& arguments) {
    Options options;
    // A small box, so that an open lid soon leads to an alarm.
    options.box.load_kg = 1;
    options.box.ice_kg = 0.8;
    for (std::size_t i = 0; i < arguments.size(); i += 2) {
        const std::string& name = arguments[i];
        if (i + 1 == arguments.size()) {
            throw std::invalid_argument("no value for " + name);
        }
        const std::string& value = arguments[i + 1];
        if (name == "--profile") {
            options.profile = static_cast<Profile>(Number(value));
        } else if (name == "--minutes") {
            options.minutes = Number(value);
        } else if (name == "--seed") {
            options.seed = Number(value);
        } else if (name == "--start") {
            options.start = Number(value);
        } else if (name == "--trip-number") {
            options.trip_number = Number(value);
        } else if (name == "--load") {
            options.box.load_celsius = std::stod(value);
        } else if (name == "--load-kg") {
            options.box.load_kg = std::stod(value);
        } else if (name == "--ice") {
            options.box.ice_celsius = std::stod(value);
        } else if (name == "--ice-kg") {
            options.box.ice_kg = std::stod(value);
        } else if (name == "--air") {
            options.air = std::stod(value);
        } else if (name == "--lid-open") {
            options.lid_open.push_back(ReadPeriod(value));
        } else if (name == "--out-of-reach") {
            options.out_of_reach.push_back(ReadPeriod(value));
        } else if (name == "--power-off") {
            options.power_off.push_back(ReadPeriod(value));
        } else if (name == "--probe-out") {
            options.probe_out.push_back(ReadPeriod(value));
        } else {
            throw std::invalid_argument("unknown option " + name);
        }
    }
    return options;
}

// Waits as long as it takes, so that a slow computer gives the same trip as a fast one.
class StandardStreams : public LineChannel {
public:
    bool Send(const Line& line) override {
        std::cout.write(line.text.data(), static_cast<std::streamsize>(line.size)) << std::endl;
        return std::cout.good();
    }
    bool Receive(Line& line, std::uint32_t) override {
        std::string text;
        if (!std::getline(std::cin, text) || text.size() > line.text.size()) {
            return false;
        }
        line.size = text.copy(line.text.data(), text.size());
        return true;
    }
};

// The parts that keep existing when the power fails.
struct Parts {
    explicit Parts(std::uint32_t seed)
        : records(64 * kSectorSize, seed),
          trips(2 * kSectorSize, seed + 1),
          calibrations(kSectorSize, seed + 2),
          probes(seed + 3),
          waves(LoraSettings{}, seed + 4) {
        probes.Add(kLoadProbe, 0);
        probes.Add(kAirProbe, 0);
    }

    SimulatedFlash records;
    SimulatedFlash trips;
    SimulatedFlash calibrations;
    SimulatedProbes probes;
    SimulatedAir waves;
    SimulatedRadio device_radio{waves, SimulatedAir::kDevice};
    SimulatedRadio gateway_radio{waves, SimulatedAir::kGateway};
};

struct Device {
    explicit Device(Parts& parts)
        : load(parts.probes, kLoadProbe),
          air(parts.probes, kAirProbe),
          log(parts.records, HostSha256),
          trips(parts.trips, log, HostSha256),
          sender(log, parts.device_radio, parts.waves, LoraSettings{}),
          calibrations(parts.calibrations, HostSha256),
          predictor(HostSha256),
          logger({load, air, kLoadProbe, parts.probes, log, trips, sender, calibrations,
                  predictor}) {}

    Ds18b20 load;
    Ds18b20 air;
    RecordLog log;
    TripKeeper trips;
    RecordSender sender;
    CalibrationStore calibrations;
    ModelPredictor predictor;
    Logger logger;
};

template <typename Status>
void Require(Status status, Status expected, const char* what) {
    if (status != expected) {
        throw std::runtime_error(std::string(what) + " failed: " +
                                 std::to_string(static_cast<int>(status)));
    }
}

void Run(const Options& options) {
    Parts parts(options.seed);
    StandardStreams streams;
    HostRecords host(streams);
    const Trip request = [&options] {
        Trip trip = MakeTrip(options.profile);
        trip.unix_seconds = options.start;
        return trip;
    }();
    RecordReceiver gateway(parts.gateway_radio, parts.waves, host, HostSha256, LoraSettings{},
                           request.device_id);
    parts.waves.OnDeviceListens([&gateway] { gateway.Listen(0); });

    auto device = std::make_unique<Device>(parts);
    for (std::uint32_t number = 1; number <= options.trip_number; ++number) {
        Require(device->logger.StartTrip(request), StartStatus::kOk, "starting the trip");
    }

    CoolBox box(options.box);
    for (std::uint32_t minute = 1; minute <= options.minutes; ++minute) {
        const double air = options.air + std::sin(minute / 130.0);
        box.AdvanceMinute(air, During(options.lid_open, minute));
        parts.probes.SetTemperature(kLoadProbe, box.Load());
        parts.probes.SetTemperature(kAirProbe, air);
        parts.probes.SetPlugged(kLoadProbe, !During(options.probe_out, minute));
        parts.waves.SetInReach(!During(options.out_of_reach, minute));
        const std::uint64_t now = std::uint64_t{minute} * 60'000'000;
        parts.waves.Advance(now > parts.waves.NowMicros() ? now - parts.waves.NowMicros() : 0);

        const bool power = !During(options.power_off, minute);
        if (power && !device) {
            parts.records.RestorePower();
            parts.probes.PowerCycle();
            device = std::make_unique<Device>(parts);
            Require(device->logger.Boot(), TripStatus::kOk, "continuing the trip");
        }
        if (!device) {
            continue;
        }
        if (!power) {
            // The power fails halfway through storing a record.
            parts.records.CutPowerAfter(kRecordSize / 2);
        }
        device->logger.Measure(options.start + minute * 60, true);
        try {
            Require(device->logger.Store(), LogStatus::kOk, "storing a record");
        } catch (const PowerCut&) {
            device.reset();
            continue;
        }
        device->logger.Send();
        device->logger.LookAhead();
    }
}

}  // namespace

int main(int count, char** values) {
    try {
        Run(Read({values + 1, values + count}));
        return 0;
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << '\n' << kUsage;
        return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
