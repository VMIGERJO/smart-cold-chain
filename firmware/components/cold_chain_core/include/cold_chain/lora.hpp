#pragma once

#include <cstddef>
#include <cstdint>

namespace cold_chain {

struct LoraSettings {
    // 7 to 12. One step up reaches further, but takes almost twice as long.
    std::uint8_t spreading_factor = 9;
    std::uint32_t bandwidth_hz = 125'000;
    // The bits sent for every 4 bits of data, 5 to 8. The extra ones repair damage.
    std::uint8_t coding_rate = 5;
    std::uint16_t preamble_symbols = 8;
};

// How long the radio transmits for a message of this many bytes, rounded up to a microsecond. For
// messages with a header and a checksum, on the SX1262.
std::uint32_t AirtimeMicros(const LoraSettings& settings, std::size_t message_size);

}  // namespace cold_chain
