#pragma once

#include "cold_chain/record.hpp"

namespace esp_platform {

// SHA-256 from the crypto library that comes with ESP-IDF.
bool PsaSha256(const std::uint8_t* data, std::size_t size, cold_chain::Digest& out);

}  // namespace esp_platform
