#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <vector>

#include "cold_chain/picture.hpp"

// The Sharp display on the other end of the wires. It draws what the bytes say, and throws
// std::logic_error on bytes that the datasheet does not allow.
class SimulatedLcd {
public:
    static constexpr std::size_t kWidth = 168;
    static constexpr std::size_t kHeight = 144;

    void Receive(const std::uint8_t* data, std::size_t size);

    // Finds text that was drawn by Picture at this scale, black on white or the other way around.
    bool Shows(const char* text, int scale) const;
    // As an image file, in the PBM format.
    void Save(std::ostream& out) const;

    bool IsBlack(std::size_t x, std::size_t y) const { return black_[y * kWidth + x]; }
    std::size_t LinesReceived() const { return lines_; }
    std::size_t DirectionChanges() const { return direction_changes_; }

private:
    std::vector<bool> black_ = std::vector<bool>(kWidth * kHeight, true);
    std::size_t lines_ = 0;
    std::size_t direction_changes_ = 0;
    bool direction_ = false;
};
