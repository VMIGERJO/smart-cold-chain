#pragma once

#include <cstddef>
#include <cstdint>

namespace cold_chain {

// The smallest area that flash memory can erase.
inline constexpr std::size_t kSectorSize = 4096;

// The flash operations the log needs. The chip and the test simulator each implement this,
// so the log itself never calls hardware.
//
// NOR flash rules that every implementation follows:
//  - an erased byte reads 0xFF;
//  - a write can only turn bits from 1 to 0;
//  - only erasing a whole sector turns them back to 1.
class FlashDevice {
public:
    FlashDevice() = default;
    virtual ~FlashDevice() = default;
    FlashDevice(const FlashDevice&) = delete;
    FlashDevice& operator=(const FlashDevice&) = delete;

    // A multiple of kSectorSize.
    virtual std::size_t Size() const = 0;

    // Each returns false when the hardware reports an error.
    virtual bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) = 0;
    virtual bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) = 0;
    virtual bool EraseSector(std::size_t offset) = 0;
};

}  // namespace cold_chain
