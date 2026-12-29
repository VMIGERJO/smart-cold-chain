#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace cold_chain {

inline constexpr char kHexDigits[] = "0123456789abcdef";

inline bool GetHexDigit(char c, std::uint8_t& out) {
    const char* const end = kHexDigits + 16;
    const char* const found = std::find(kHexDigits, end, c);
    out = static_cast<std::uint8_t>(found - kHexDigits);
    return found != end;
}

// Reads two digits for each byte. `text` must hold that many characters, or end with a zero.
template <std::size_t Size>
bool GetHex(const char* text, std::array<std::uint8_t, Size>& bytes) {
    for (std::size_t i = 0; i < Size; ++i) {
        std::uint8_t high = 0;
        std::uint8_t low = 0;
        if (!GetHexDigit(text[2 * i], high) || !GetHexDigit(text[2 * i + 1], low)) {
            return false;
        }
        bytes[i] = static_cast<std::uint8_t>(high << 4U | low);
    }
    return true;
}

}  // namespace cold_chain
