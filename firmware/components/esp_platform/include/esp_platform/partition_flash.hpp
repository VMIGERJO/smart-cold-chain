#pragma once

#include "cold_chain/flash_device.hpp"
#include "esp_partition.h"

namespace esp_platform {

// One partition of the chip's flash.
class PartitionFlash : public cold_chain::FlashDevice {
public:
    explicit PartitionFlash(const esp_partition_t& partition) : partition_(partition) {}

    std::size_t Size() const override { return partition_.size; }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override;
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override;
    bool EraseSector(std::size_t offset) override;

private:
    const esp_partition_t& partition_;
};

}  // namespace esp_platform
