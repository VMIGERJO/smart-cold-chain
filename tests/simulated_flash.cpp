#include "simulated_flash.hpp"

#include <algorithm>
#include <stdexcept>

SimulatedFlash::SimulatedFlash(std::size_t size, std::uint32_t seed)
    : cells_(size, std::uint8_t{0xFF}), random_(seed) {
    if (size % cold_chain::kSectorSize != 0) {
        throw std::invalid_argument("size is not a whole number of sectors");
    }
}

void SimulatedFlash::RestorePower() {
    powered_ = true;
    steps_left_.reset();
}

void SimulatedFlash::RequirePower() const {
    if (!powered_) {
        throw std::logic_error("flash used without power");
    }
}

void SimulatedFlash::Cut() {
    powered_ = false;
    throw PowerCut{};
}

std::uint8_t SimulatedFlash::RandomByte() { return static_cast<std::uint8_t>(random_() & 0xFFU); }

void SimulatedFlash::FlipBit(std::size_t offset, unsigned bit) {
    cells_.at(offset) = static_cast<std::uint8_t>(cells_.at(offset) ^ (1U << bit));
}

bool SimulatedFlash::Read(std::size_t offset, std::uint8_t* data, std::size_t size) {
    RequirePower();
    if (fail_next_read_) {
        fail_next_read_ = false;
        return false;
    }
    if (offset > cells_.size() || size > cells_.size() - offset) {
        return false;
    }
    std::copy_n(cells_.begin() + static_cast<std::ptrdiff_t>(offset), size, data);
    return true;
}

bool SimulatedFlash::Write(std::size_t offset, const std::uint8_t* data, std::size_t size) {
    RequirePower();
    if (offset > cells_.size() || size > cells_.size() - offset) {
        return false;
    }
    std::size_t complete = size;
    bool power_fails = false;
    if (steps_left_.has_value()) {
        complete = std::min(size, *steps_left_);
        *steps_left_ -= complete;
        power_fails = *steps_left_ == 0;
    }
    if (corrupt_next_write_) {
        corrupt_next_write_ = false;
        complete = size / 2;
    }
    for (std::size_t i = 0; i < complete; ++i) {
        std::uint8_t& cell = cells_[offset + i];
        if ((data[i] & ~cell) != 0) {
            ++illegal_writes_;
        }
        cell = static_cast<std::uint8_t>(cell & data[i]);
    }
    if (power_fails) {
        // A chip programs up to 256 bytes at once, so the bytes that did not finish may each have
        // some of their bits written. Half the time only one byte does.
        const bool scattered = (random_() & 1U) != 0;
        const std::size_t touched = scattered ? size : std::min(size, complete + 1);
        for (std::size_t i = complete; i < touched; ++i) {
            std::uint8_t& cell = cells_[offset + i];
            cell = static_cast<std::uint8_t>(cell & (data[i] | RandomByte()));
        }
        Cut();
    }
    return true;
}

bool SimulatedFlash::EraseSector(std::size_t offset) {
    RequirePower();
    if (offset % cold_chain::kSectorSize != 0 || offset >= cells_.size()) {
        return false;
    }
    const auto first = cells_.begin() + static_cast<std::ptrdiff_t>(offset);
    const auto last = first + static_cast<std::ptrdiff_t>(cold_chain::kSectorSize);
    if (steps_left_.has_value()) {
        if (*steps_left_ == 0) {
            std::transform(first, last, first, [this](std::uint8_t cell) {
                return static_cast<std::uint8_t>(cell | RandomByte());
            });
            Cut();
        }
        --*steps_left_;
    }
    std::fill(first, last, std::uint8_t{0xFF});
    return true;
}
