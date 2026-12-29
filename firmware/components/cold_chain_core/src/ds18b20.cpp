#include "cold_chain/ds18b20.hpp"

#include <algorithm>

namespace cold_chain {
namespace {

// Commands from the DS18B20 datasheet.
constexpr std::uint8_t kReadId = 0x33;
constexpr std::uint8_t kMatchId = 0x55;
constexpr std::uint8_t kStartMeasurement = 0x44;
constexpr std::uint8_t kWriteSettings = 0x4E;
constexpr std::uint8_t kReadResult = 0xBE;

// The first byte of the number of every DS18B20.
constexpr std::uint8_t kFamily = 0x28;
constexpr std::uint8_t kUnusedAlarmByte = 0x00;
constexpr std::uint8_t kTwelveBits = 0x7F;
constexpr std::uint8_t kBusy = 0x00;
constexpr std::uint8_t kNobodyAnswers = 0xFF;

// The result: temperature in two bytes, two alarm bytes, settings, three spare bytes, checksum.
constexpr std::size_t kResultSize = 9;
constexpr std::size_t kSettingsOffset = 4;

// Temperatures in sixteenths of a degree.
constexpr std::int32_t kPowerOnValue = 85 * 16;
constexpr std::int32_t kLowest = -55 * 16;
constexpr std::int32_t kHighest = 125 * 16;

constexpr int kReadAttempts = 3;

// Rounds to the nearest hundredth of a degree.
std::int16_t ToCentiCelsius(std::int32_t sixteenths) {
    const std::int32_t quarters = sixteenths * 25;  // 100 / 16 is 25 / 4
    return static_cast<std::int16_t>((quarters + (quarters < 0 ? -2 : 2)) / 4);
}

}  // namespace

std::uint8_t OneWireCrc(const std::uint8_t* data, std::size_t size) {
    std::uint8_t crc = 0;
    for (std::size_t i = 0; i < size; ++i) {
        crc = static_cast<std::uint8_t>(crc ^ data[i]);
        for (int bit = 0; bit < 8; ++bit) {
            const bool carry = (crc & 1U) != 0;
            crc = static_cast<std::uint8_t>((crc >> 1U) ^ (carry ? 0x8CU : 0U));
        }
    }
    return crc;
}

bool ReadProbeId(OneWireBus& bus, ProbeId& out) {
    if (!bus.Reset()) {
        return false;
    }
    bus.WriteByte(kReadId);
    ProbeId id{};
    for (std::uint8_t& byte : id) {
        byte = bus.ReadByte();
    }
    // Two probes at once give a mix of their numbers, and that does not fit its checksum.
    if (id[0] != kFamily || OneWireCrc(id.data(), id.size() - 1) != id.back()) {
        return false;
    }
    out = id;
    return true;
}

bool Ds18b20::Select() {
    if (!bus_.Reset()) {
        return false;
    }
    bus_.WriteByte(kMatchId);
    for (const std::uint8_t byte : id_) {
        bus_.WriteByte(byte);
    }
    return true;
}

void Ds18b20::Start() {
    started_ = false;
    if (!Select()) {
        return;
    }
    // Sent every time, because a probe that lost power goes back to its saved resolution.
    bus_.WriteByte(kWriteSettings);
    bus_.WriteByte(kUnusedAlarmByte);
    bus_.WriteByte(kUnusedAlarmByte);
    bus_.WriteByte(kTwelveBits);
    if (!Select()) {
        return;
    }
    bus_.WriteByte(kStartMeasurement);
    // Without this check, a probe that missed the command would hand over its old temperature.
    started_ = bus_.ReadByte() == kBusy;
}

SensorReading Ds18b20::Read() {
    SensorReading reading;
    for (int attempt = 0; attempt < kReadAttempts; ++attempt) {
        reading = ReadOnce();
        if (reading.status != SensorStatus::kChecksumError) {
            break;
        }
    }
    started_ = false;
    return reading;
}

SensorReading Ds18b20::ReadOnce() {
    if (!Select()) {
        return {0, SensorStatus::kMissing};
    }
    bus_.WriteByte(kReadResult);
    std::array<std::uint8_t, kResultSize> result{};
    for (std::uint8_t& byte : result) {
        byte = bus_.ReadByte();
    }
    if (std::all_of(result.begin(), result.end(),
                    [](std::uint8_t byte) { return byte == kNobodyAnswers; })) {
        return {0, SensorStatus::kMissing};
    }
    if (OneWireCrc(result.data(), kResultSize - 1) != result[kResultSize - 1]) {
        return {0, SensorStatus::kChecksumError};
    }
    const auto sixteenths = static_cast<std::int16_t>(
        static_cast<std::uint16_t>(result[0] | (static_cast<unsigned>(result[1]) << 8U)));
    // The settings byte is wrong when the wire is shorted (all zeros has a correct checksum) or
    // when the probe restarted. A restarted probe also holds 85 °C, so a real 85.00 is refused too.
    if (!started_ || result[kSettingsOffset] != kTwelveBits || sixteenths == kPowerOnValue) {
        return {0, SensorStatus::kNotMeasured};
    }
    if (sixteenths < kLowest || sixteenths > kHighest) {
        return {0, SensorStatus::kOutOfRange};
    }
    return {ToCentiCelsius(sixteenths), SensorStatus::kOk};
}

void MeasureTemperatures(Ds18b20& load, Ds18b20& air, Delay& delay, Reading& reading) {
    load.Start();
    air.Start();
    delay.WaitMs(kConversionMs);
    reading.load = load.Read();
    reading.air = air.Read();
}

}  // namespace cold_chain
