#pragma once

#include <cstddef>

#include "cold_chain/host_records.hpp"

namespace cold_chain {

// Puts lines together from the characters that a cable delivers.
class LineReader {
public:
    // Returns true when `line` is whole, without its line end. A line that is too long is dropped.
    bool Add(char character, Line& line) {
        if (character == '\r') {
            return false;
        }
        if (character != '\n') {
            too_long_ = too_long_ || reading_.size == reading_.text.size();
            if (!too_long_) {
                reading_.text[reading_.size] = character;
                ++reading_.size;
            }
            return false;
        }
        const bool whole = !too_long_;
        if (whole) {
            line = reading_;
        }
        reading_.size = 0;
        too_long_ = false;
        return whole;
    }

private:
    Line reading_;
    bool too_long_ = false;
};

}  // namespace cold_chain
