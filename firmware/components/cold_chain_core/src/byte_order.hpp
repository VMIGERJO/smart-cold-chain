#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cold_chain {

// Numbers in flash are stored lowest byte first.
template <typename Unsigned, std::size_t Size>
void PutNumber(std::array<std::uint8_t, Size>& bytes, std::size_t offset, Unsigned value) {
    for (std::size_t i = 0; i < sizeof(Unsigned); ++i) {
        bytes[offset + i] = static_cast<std::uint8_t>(value >> (8U * i));
    }
}

template <typename Unsigned, std::size_t Size>
Unsigned GetNumber(const std::array<std::uint8_t, Size>& bytes, std::size_t offset) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < sizeof(Unsigned); ++i) {
        value |= static_cast<std::uint64_t>(bytes[offset + i]) << (8U * i);
    }
    return static_cast<Unsigned>(value);
}

}  // namespace cold_chain
