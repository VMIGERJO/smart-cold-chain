#pragma once

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "cold_chain/console.hpp"
#include "cold_chain/device.hpp"
#include "cold_chain/record_receiver.hpp"
#include "esp_platform/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_lcd.hpp"
#include "simulated_probes.hpp"
#include "simulated_radio.hpp"
#include "test_support.hpp"

// The whole device on simulated parts, with a gateway in reach, for tests that press its button and
// read its display.
class DeviceBench : public ::testing::Test {
protected:
    struct Hang {};  // thrown by the model, because only a restart ends a hang

    class Model : public cold_chain::Predictor {
    public:
        bool Predict(const cold_chain::History&, cold_chain::Forecast& out) override {
            if (hangs) {
                throw Hang{};
            }
            out.fill(500);
            return true;
        }
        bool hangs = false;
    };

    class Gateway : public cold_chain::ReceivedRecords {
    public:
        bool Open(const cold_chain::Trip&, const cold_chain::Digest& hash,
                  cold_chain::ReceivedUpTo& position) override {
            if (hash != trip) {
                trip = hash;
                saved = {};
            }
            if (saved.next_sequence > 0) {
                position = saved;
            }
            return true;
        }
        bool Save(const cold_chain::RecordBytes& bytes, const cold_chain::Digest&) override {
            ++saved.next_sequence;
            saved.last_hash = cold_chain::StoredHash(bytes);
            return true;
        }
        std::uint32_t UnixSeconds() override { return seconds; }

        cold_chain::Digest trip{};
        cold_chain::ReceivedUpTo saved;
        std::uint32_t seconds = 0;
    };

    class ChipClock : public cold_chain::WallClock {
    public:
        bool IsSet() override { return set; }
        std::uint32_t Seconds() override { return seconds; }
        void Set(std::uint32_t unix_seconds) override {
            seconds = unix_seconds;
            set = true;
        }
        std::uint32_t seconds = 0;
        bool set = false;
    };

    class Wires : public cold_chain::DisplayPort {
    public:
        bool Send(const std::uint8_t* data, std::size_t size) override {
            lcd.Receive(data, size);
            return true;
        }
        SimulatedLcd lcd;
    };

    class Pins : public cold_chain::AlarmOutput {
    public:
        void Set(const cold_chain::Signals& signals) override { now = signals; }
        cold_chain::Signals now;
    };

    class Numbers : public cold_chain::ProbeNumberStore {
    public:
        cold_chain::ProbeNumbers Load() override { return numbers; }
        bool Save(const cold_chain::ProbeNumbers& to_save) override {
            if (works) {
                numbers = to_save;
            }
            return works;
        }
        cold_chain::ProbeNumbers numbers;
        bool works = true;
    };

    // Everything that is gone when the device restarts.
    struct Running {
        explicit Running(DeviceBench& bench)
            : load(bench.probes, kLoadProbe),
              air(bench.probes, kAirProbe),
              log(bench.records, HostSha256),
              trips(bench.trip_flash, log, HostSha256),
              seal(bench.device_keys, esp_platform::PsaAes256Gcm()),
              sender(log, bench.device_radio, seal, bench.waves, cold_chain::LoraSettings{}),
              calibrations(bench.calibration_flash, HostSha256),
              predictor(bench.model, bench.note),
              logger({load, air, kLoadProbe, bench.probes, log, trips, sender, calibrations,
                      predictor, bench.lid, bench.battery}),
              display(bench.wires),
              device({logger, log, trips, sender, predictor, bench.clock, display, bench.pins,
                      bench.lid, MakeTrip().device_id, true}),
              console({device, logger, trips, log, sender, predictor, bench.clock, bench.probes,
                       bench.probes, load, kLoadProbe, calibrations, bench.numbers, bench.lid,
                       bench.device_keys, HostSha256}) {}

        cold_chain::Ds18b20 load;
        cold_chain::Ds18b20 air;
        cold_chain::RecordLog log;
        cold_chain::TripKeeper trips;
        cold_chain::DeviceSeal seal;
        cold_chain::RecordSender sender;
        cold_chain::CalibrationStore calibrations;
        cold_chain::GuardedPredictor predictor;
        cold_chain::Logger logger;
        cold_chain::SharpDisplay display;
        cold_chain::Device device;
        cold_chain::Console console;
    };

    void SetUp() override {
        probes.Add(kLoadProbe, 5);
        probes.Add(kAirProbe, 21);
        ASSERT_TRUE(device_keys.Load());
        ASSERT_TRUE(device_keys.Change(TestKey(1), false));
        ASSERT_TRUE(gateway_keys.Load());
        ASSERT_TRUE(gateway_keys.Change(TestKey(1), true));
        waves.OnDeviceListens([this] { receiver.Listen(0); });
        Restart();
    }

    void Restart() {
        running = std::make_unique<Running>(*this);
        running->device.Boot();
    }
    void CutPower() {
        records.RestorePower();
        probes.PowerCycle();
        note = 0x9E3779B9;
        clock.seconds = 0;
        clock.set = false;
        Restart();
    }

    void Minute(double celsius = 5) {
        waves.Advance(60'000'000);
        clock.seconds += 60;
        probes.SetTemperature(kLoadProbe, celsius);
        running->device.Minute();
    }
    void Press() { running->device.Handle(cold_chain::Press::kShort); }
    void Hold() { running->device.Handle(cold_chain::Press::kLong); }
    void Seconds(int count) {
        for (int i = 0; i < count; ++i) {
            running->device.Second();
        }
    }
    void Start() {
        ASSERT_EQ(running->device.StartTrip(cold_chain::Profile::kCold, true),
                  cold_chain::StartStatus::kOk);
    }

    ::testing::AssertionResult Shows(const char* text, int scale = 2) const {
        return wires.lcd.Shows(text, scale)
                   ? ::testing::AssertionSuccess()
                   : ::testing::AssertionFailure() << "the display does not show " << text;
    }
    std::string Say(const char* line) {
        cold_chain::Console::Reply reply{};
        running->console.Execute(line, reply);
        return reply.data();
    }
    std::vector<cold_chain::Record> Stored() {
        Collector collector;
        EXPECT_EQ(running->log.ForEach(collector), cold_chain::LogStatus::kOk);
        return collector.records;
    }

    SimulatedFlash records{cold_chain::kSectorSize, 1};  // room for 64 records
    SimulatedFlash trip_flash{2 * cold_chain::kSectorSize, 2};
    SimulatedFlash calibration_flash{cold_chain::kSectorSize, 3};
    SimulatedFlash device_key_flash{2 * cold_chain::kSectorSize, 6};
    SimulatedFlash gateway_key_flash{2 * cold_chain::kSectorSize, 7};
    cold_chain::RadioKeys device_keys{device_key_flash, HostSha256};
    cold_chain::RadioKeys gateway_keys{gateway_key_flash, HostSha256};
    SimulatedProbes probes{4};
    SimulatedAir waves{cold_chain::LoraSettings{}, 5};
    SimulatedRadio device_radio{waves, SimulatedAir::kDevice};
    SimulatedRadio gateway_radio{waves, SimulatedAir::kGateway};
    Gateway gateway;
    cold_chain::RecordReceiver receiver{gateway_radio, gateway_keys,
                                        esp_platform::PsaAes256Gcm(), waves, gateway, HostSha256,
                                        cold_chain::LoraSettings{}};
    Model model;
    std::uint32_t note = 0;
    ChipClock clock;
    Wires wires;
    Pins pins;
    Numbers numbers;
    FakeLid lid;
    FakeBattery battery;
    std::unique_ptr<Running> running;
};
