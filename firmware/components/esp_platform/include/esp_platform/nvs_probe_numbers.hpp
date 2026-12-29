#pragma once

#include "cold_chain/console.hpp"

namespace esp_platform {

// The probe numbers in NVS, the storage for settings that comes with ESP-IDF. Start NVS first.
class NvsProbeNumbers : public cold_chain::ProbeNumberStore {
public:
    cold_chain::ProbeNumbers Load() override;
    bool Save(const cold_chain::ProbeNumbers& numbers) override;
};

}  // namespace esp_platform
