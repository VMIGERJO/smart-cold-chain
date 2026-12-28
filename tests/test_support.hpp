#pragma once

#include <vector>

#include "cold_chain/record_log.hpp"

class Collector : public cold_chain::RecordSink {
public:
    void OnRecord(const cold_chain::Record& record) override { records.push_back(record); }
    std::vector<cold_chain::Record> records;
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
    return reading;
}
