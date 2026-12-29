// One trip of a simulated cool box: the real device and gateway code, on simulated parts.
//
// The gateway side talks over standard input and output, in the same lines that a gateway board
// would use over its USB cable. See HostRecords.
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "cold_chain/host_records.hpp"
#include "cold_chain/logger.hpp"
#include "cold_chain/model_predictor.hpp"
#include "esp_platform/psa_aes_gcm.hpp"
#include "random_key.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_probes.hpp"
#include "simulated_radio.hpp"
#include "test_support.hpp"
#include "trip_options.hpp"

using namespace cold_chain;

namespace {

TripOptions ReadAll(const std::vector<std::string>& arguments) {
    TripOptions options;
    // A small box, so that an open lid soon leads to an alarm.
    options.box.load_kg = 1;
    options.box.ice_kg = 0.8;
    for (std::size_t i = 0; i < arguments.size(); i += 2) {
        if (i + 1 == arguments.size() || !options.Read(arguments[i], arguments[i + 1])) {
            throw std::invalid_argument("unknown option, or no value: " + arguments[i]);
        }
    }
    return options;
}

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
        const RadioKey key = RandomKey();
        RadioKeys device_keys(device_key_flash, HostSha256);
        if (!device_keys.Load() || !device_keys.Change(key, false) || !gateway_keys.Load() ||
            !gateway_keys.Change(key, true)) {
            throw std::runtime_error("pairing failed");
        }
    }

    SimulatedFlash records;
    SimulatedFlash trips;
    SimulatedFlash calibrations;
    SimulatedFlash device_key_flash{2 * kSectorSize, 1};
    SimulatedFlash gateway_key_flash{2 * kSectorSize, 2};
    RadioKeys gateway_keys{gateway_key_flash, HostSha256};
    FakeLid lid;
    FakeBattery battery;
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
          keys(parts.device_key_flash, HostSha256),
          seal(keys, esp_platform::PsaAes256Gcm()),
          sender(log, parts.device_radio, seal, parts.waves, LoraSettings{}),
          calibrations(parts.calibrations, HostSha256),
          predictor(HostSha256),
          logger({load, air, kLoadProbe, parts.probes, log, trips, sender, calibrations,
                  predictor, parts.lid, parts.battery}) {
        if (!keys.Load()) {
            throw std::runtime_error("reading the radio key failed");
        }
    }

    Ds18b20 load;
    Ds18b20 air;
    RecordLog log;
    TripKeeper trips;
    RadioKeys keys;
    DeviceSeal seal;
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

void Run(const TripOptions& options) {
    Parts parts(options.seed);
    StandardStreams streams;
    HostRecords host(streams);
    const Trip request = [&options] {
        Trip trip = MakeTrip(options.profile);
        trip.unix_seconds = options.start;
        return trip;
    }();
    RecordReceiver gateway(parts.gateway_radio, parts.gateway_keys, esp_platform::PsaAes256Gcm(),
                           parts.waves, host, HostSha256, LoraSettings{});
    parts.waves.OnDeviceListens([&gateway] { gateway.Listen(0); });

    auto device = std::make_unique<Device>(parts);
    for (std::uint32_t number = 1; number <= options.trip_number; ++number) {
        Require(device->logger.StartTrip(request), StartStatus::kOk, "starting the trip");
    }

    CoolBox box(options.box);
    for (std::uint32_t minute = 1; minute <= options.minutes; ++minute) {
        const double air = options.Air(minute);
        box.AdvanceMinute(air, During(options.lid_open, minute));
        parts.probes.SetTemperature(kLoadProbe, box.Load());
        parts.probes.SetTemperature(kAirProbe, air);
        parts.probes.SetPlugged(kLoadProbe, !During(options.probe_out, minute));
        parts.lid.is_open = During(options.lid_open, minute);
        parts.battery.millivolts = static_cast<std::uint32_t>(options.Battery(minute) * 1000);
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
        Run(ReadAll({values + 1, values + count}));
        return 0;
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << "\ncold_chain_trip " << TripOptions::Usage();
        return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
