#include "esp_platform/nvs_probe_numbers.hpp"

#include <algorithm>
#include <array>

#include "nvs.h"

namespace esp_platform {
namespace {

constexpr char kSpace[] = "cold_chain";
constexpr char kKey[] = "probes";
using Bytes = std::array<std::uint8_t, 16>;  // the load probe, then the other

}  // namespace

cold_chain::ProbeNumbers NvsProbeNumbers::Load() {
    cold_chain::ProbeNumbers numbers;
    nvs_handle_t handle = 0;
    if (nvs_open(kSpace, NVS_READONLY, &handle) != ESP_OK) {
        return numbers;
    }
    Bytes bytes{};
    std::size_t size = bytes.size();
    if (nvs_get_blob(handle, kKey, bytes.data(), &size) == ESP_OK && size == bytes.size()) {
        std::copy_n(bytes.begin(), 8, numbers.load.begin());
        std::copy_n(bytes.begin() + 8, 8, numbers.air.begin());
    }
    nvs_close(handle);
    return numbers;
}

bool NvsProbeNumbers::Save(const cold_chain::ProbeNumbers& numbers) {
    nvs_handle_t handle = 0;
    if (nvs_open(kSpace, NVS_READWRITE, &handle) != ESP_OK) {
        return false;
    }
    Bytes bytes{};
    std::copy(numbers.load.begin(), numbers.load.end(), bytes.begin());
    std::copy(numbers.air.begin(), numbers.air.end(), bytes.begin() + 8);
    const bool saved = nvs_set_blob(handle, kKey, bytes.data(), bytes.size()) == ESP_OK &&
                       nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return saved;
}

}  // namespace esp_platform
