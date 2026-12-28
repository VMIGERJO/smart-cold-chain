#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "cold_chain/flash_device.hpp"

// Thrown at the moment the power fails. It unwinds out of the log code, which therefore stops in
// the middle of what it was doing, as a real processor would.
struct PowerCut {};

// Flash memory in RAM that follows the NOR rules and can lose power during a write or an erase.
class SimulatedFlash : public cold_chain::FlashDevice {
public:
    SimulatedFlash(std::size_t size, std::uint32_t seed);

    // Cuts the power after this many more steps. Writing one byte is a step; so is erasing one
    // sector. The operation under way is left half done, with random bits.
    void CutPowerAfter(std::size_t steps) { steps_left_ = steps; }
    void RestorePower();

    // Makes the next write stop halfway and report success, as a failing chip might.
    void CorruptNextWrite() { corrupt_next_write_ = true; }
    // Makes the next read report an error.
    void FailNextRead() { fail_next_read_ = true; }
    void FlipBit(std::size_t offset, unsigned bit);

    // Writes that tried to turn a 0 back into a 1. Must stay 0.
    std::size_t IllegalWrites() const { return illegal_writes_; }

    std::size_t Size() const override { return cells_.size(); }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override;
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override;
    bool EraseSector(std::size_t offset) override;

private:
    void RequirePower() const;
    [[noreturn]] void Cut();
    std::uint8_t RandomByte();

    std::vector<std::uint8_t> cells_;
    std::mt19937 random_;
    std::optional<std::size_t> steps_left_;
    bool powered_ = true;
    bool corrupt_next_write_ = false;
    bool fail_next_read_ = false;
    std::size_t illegal_writes_ = 0;
};
