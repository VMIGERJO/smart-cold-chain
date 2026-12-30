#pragma once

#include <vector>

#include "cold_chain/battery.hpp"
#include "cold_chain/calibration.hpp"
#include "cold_chain/ds18b20.hpp"
#include "cold_chain/lid.hpp"
#include "cold_chain/record_log.hpp"
#include "cold_chain/trip.hpp"
#include "device_kit/radio_keys.hpp"

// Invented probe numbers. 0x28 is the family code of the DS18B20.
inline constexpr cold_chain::ProbeId kLoadProbe{0x28, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x29};
inline constexpr cold_chain::ProbeId kAirProbe{0x28, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x70};

class Collector : public cold_chain::RecordSink {
public:
    void OnRecord(const cold_chain::Record& record) override { records.push_back(record); }
    std::vector<cold_chain::Record> records;
};

// Keys for tests only. A real key is random, and exists in two boards and nowhere else.
inline cold_chain::RadioKey TestKey(std::uint8_t number) {
    cold_chain::RadioKey key;
    key.fill(number);
    return key;
}

// A battery pack and a lid that are as the test says.
class FakeBattery : public cold_chain::BatteryGauge {
public:
    bool Read(std::uint32_t& out) override {
        out = millivolts;
        return works;
    }
    std::uint32_t millivolts = 5'160;
    bool works = true;
};

class FakeLid : public cold_chain::LidSensor {
public:
    bool IsOpen() override { return is_open; }
    cold_chain::Lid Take() override {
        const bool opened = is_open || was_open;
        was_open = false;
        return opened ? cold_chain::Lid::kOpened : cold_chain::Lid::kClosed;
    }
    bool is_open = false;
    bool was_open = false;
};

// An invented reading that differs for every `n`.
inline cold_chain::Reading MakeReading(std::uint32_t n) {
    using cold_chain::SensorStatus;
    cold_chain::Reading reading;
    reading.unix_seconds = 1'800'000'000U + n * 60U;
    reading.clock_was_set = true;
    reading.device_id = 0xDE300000000001;
    reading.load = {static_cast<std::int16_t>(400 + n % 200), SensorStatus::kOk};
    reading.air = {static_cast<std::int16_t>(2000 + n % 700), SensorStatus::kOk};
    reading.lid = n % 10 == 0 ? cold_chain::Lid::kOpened : cold_chain::Lid::kClosed;
    reading.battery = static_cast<std::uint8_t>(200 + n % 50);
    reading.battery_is_low = n % 50 < 10;
    return reading;
}

// An invented trip. TripKeeper fills in the number and the limits.
inline cold_chain::Trip MakeTrip(cold_chain::Profile profile = cold_chain::Profile::kCold) {
    cold_chain::Trip trip;
    trip.unix_seconds = 1'800'000'000U;
    trip.clock_was_set = true;
    trip.simulated = true;
    trip.device_id = 0xDE300000000001;
    trip.profile = profile;
    return trip;
}

// Invented: the probe shows 0.4, 0.3 and 0.8 °C too much at -10, 20 and 50 °C.
inline cold_chain::Calibration MakeCalibration(const cold_chain::ProbeId& probe) {
    return {probe, 1'800'000'000U, {{{-960, -1000}, {2030, 2000}, {5080, 5000}}}};
}
