#include "simulated_lcd.hpp"

#include <ostream>
#include <stdexcept>

void SimulatedLcd::Receive(const std::uint8_t* data, std::size_t size) {
    if (size < 2 || (data[0] & 0xF8U) != 0) {
        throw std::logic_error("not a command of this display");
    }
    const bool direction = (data[0] & 0x02U) != 0;
    direction_changes_ += direction != direction_ ? 1U : 0U;
    direction_ = direction;
    if ((data[0] & 0x01U) == 0) {
        return;
    }
    constexpr std::size_t kLine = 1 + kWidth / 8 + 1;
    if ((size - 2) % kLine != 0 || data[size - 1] != 0) {
        throw std::logic_error("a line of the wrong length");
    }
    for (std::size_t at = 1; at + 1 < size; at += kLine) {
        const std::size_t number = data[at];
        if (number < 1 || number > kHeight || data[at + kLine - 1] != 0) {
            throw std::logic_error("no such line");
        }
        for (std::size_t x = 0; x < kWidth; ++x) {
            const bool white = ((static_cast<unsigned>(data[at + 1 + x / 8]) >> (x % 8)) & 1U) != 0;
            black_[(number - 1) * kWidth + x] = !white;
        }
        ++lines_;
    }
}

bool SimulatedLcd::Shows(const char* text, int scale) const {
    cold_chain::Picture picture;
    picture.Text(0, 0, scale, text);
    const auto width = static_cast<std::size_t>(cold_chain::Picture::TextWidth(text, scale));
    const auto height = static_cast<std::size_t>(7 * scale);
    if (width > kWidth) {
        return false;
    }
    const auto matches = [&](std::size_t left, std::size_t top, bool inverted) {
        for (std::size_t y = 0; y < height; ++y) {
            for (std::size_t x = 0; x < width; ++x) {
                const bool wanted = picture.IsBlack(static_cast<int>(x), static_cast<int>(y));
                if (IsBlack(left + x, top + y) != (wanted != inverted)) {
                    return false;
                }
            }
        }
        return true;
    };
    for (std::size_t top = 0; top + height <= kHeight; ++top) {
        for (std::size_t left = 0; left + width <= kWidth; ++left) {
            if (matches(left, top, false) || matches(left, top, true)) {
                return true;
            }
        }
    }
    return false;
}

void SimulatedLcd::Save(std::ostream& out) const {
    out << "P1\n" << kWidth << ' ' << kHeight << '\n';
    for (std::size_t y = 0; y < kHeight; ++y) {
        for (std::size_t x = 0; x < kWidth; ++x) {
            out << (IsBlack(x, y) ? '1' : '0');
        }
        out << '\n';
    }
}
