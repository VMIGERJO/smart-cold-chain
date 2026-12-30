#include "esp_platform/partition_flash.hpp"

namespace esp_platform {

bool PartitionFlash::Read(std::size_t offset, std::uint8_t* data, std::size_t size) {
    return esp_partition_read(&partition_, offset, data, size) == ESP_OK;
}

bool PartitionFlash::Write(std::size_t offset, const std::uint8_t* data, std::size_t size) {
    return esp_partition_write(&partition_, offset, data, size) == ESP_OK;
}

bool PartitionFlash::EraseSector(std::size_t offset) {
    return esp_partition_erase_range(&partition_, offset, device_kit::kSectorSize) == ESP_OK;
}

}  // namespace esp_platform
