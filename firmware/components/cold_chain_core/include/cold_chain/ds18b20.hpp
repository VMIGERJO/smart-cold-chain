#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/one_wire_bus.hpp"
#include "cold_chain/record.hpp"

namespace cold_chain {

// The number burned into every probe. It tells the probes on one wire apart.
using ProbeId = std::array<std::uint8_t, 8>;

// The longest a probe needs for one measurement at 12 bits, from the datasheet.
inline constexpr std::uint32_t kConversionMs = 750;

// The checksum that 1-Wire devices use (x^8 + x^5 + x^4 + 1).
std::uint8_t OneWireCrc(const std::uint8_t* data, std::size_t size);

// Reads the number of a probe that is alone on the wire. Returns false if there is none, or if two
// answer at once.
bool ReadProbeId(OneWireBus& bus, ProbeId& out);

// One DS18B20 temperature probe. It needs its own power wire: a probe that takes its power from
// the data wire cannot report that it is measuring.
class Ds18b20 {
public:
    // `bus` must outlive the probe.
    Ds18b20(OneWireBus& bus, const ProbeId& id) : bus_(bus), id_(id) {}

    // Starts a measurement. Call Read after kConversionMs.
    void Start();

    // The result of the last Start. Status is kOk only for a fresh and checked temperature.
    SensorReading Read();

private:
    bool Select();
    SensorReading ReadOnce();

    OneWireBus& bus_;
    ProbeId id_;
    bool started_ = false;
};

// Measures both probes at the same time and stores the results in `reading`.
void MeasureTemperatures(Ds18b20& load, Ds18b20& air, Delay& delay, Reading& reading);

}  // namespace cold_chain
