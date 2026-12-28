#include "cold_chain/lora.hpp"

#include <algorithm>

namespace cold_chain {

// The formula from the datasheet of the SX1262, for spreading factors 7 to 12.
std::uint32_t AirtimeMicros(const LoraSettings& settings, std::size_t message_size) {
    constexpr std::uint64_t kMicrosPerSecond = 1'000'000;
    constexpr std::int64_t kHeaderBits = 20;
    constexpr std::int64_t kChecksumBits = 16;
    constexpr std::uint64_t kSlowSymbolMicros = 16'000;

    const std::int64_t factor = settings.spreading_factor;
    const std::uint64_t chips = std::uint64_t{1} << settings.spreading_factor;
    // Slow symbols carry two bits less, so that a drifting clock does not spoil them. The radio
    // library makes the same choice.
    const bool slow = chips * kMicrosPerSecond >= kSlowSymbolMicros * settings.bandwidth_hz;

    const std::int64_t bits = std::max<std::int64_t>(
        0, 8 * static_cast<std::int64_t>(message_size) + kChecksumBits + kHeaderBits + 8 -
               4 * factor);
    const std::int64_t bits_per_block = 4 * (slow ? factor - 2 : factor);
    const std::int64_t blocks = (bits + bits_per_block - 1) / bits_per_block;
    const auto data_symbols = static_cast<std::uint64_t>(8 + blocks * settings.coding_rate);

    // In quarters of a symbol, because the preamble ends with 4.25 extra symbols.
    const std::uint64_t quarters = 4 * (settings.preamble_symbols + data_symbols) + 17;
    const std::uint64_t divisor = std::uint64_t{4} * settings.bandwidth_hz;
    return static_cast<std::uint32_t>((quarters * chips * kMicrosPerSecond + divisor - 1) /
                                      divisor);
}

}  // namespace cold_chain
