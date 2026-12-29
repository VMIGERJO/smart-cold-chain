#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cold_chain {

// What the display shows: 168 by 144 dots, each black or white.
class Picture {
public:
    static constexpr int kWidth = 168;
    static constexpr int kHeight = 144;
    // One line of dots, the leftmost in the lowest bit of the first byte. A 1 is white.
    using Line = std::array<std::uint8_t, kWidth / 8>;

    Picture() { Fill(0, 0, kWidth, kHeight, false); }

    // Dots outside the picture are left out.
    void Fill(int x, int y, int width, int height, bool black);

    // Capitals, digits and a few signs, 5 by 7 dots, each `scale` dots wide and high. Another
    // character shows as an empty box.
    void Text(int x, int y, int scale, const char* text, bool black = true);
    static int TextWidth(const char* text, int scale);

    bool IsBlack(int x, int y) const {
        const auto column = static_cast<std::size_t>(x);
        return ((lines_[static_cast<std::size_t>(y)][column / 8] >> (column % 8)) & 1U) == 0;
    }
    const Line& At(int y) const { return lines_[static_cast<std::size_t>(y)]; }

private:
    std::array<Line, kHeight> lines_{};
};

}  // namespace cold_chain
