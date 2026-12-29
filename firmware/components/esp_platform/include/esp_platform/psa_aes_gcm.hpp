#pragma once

#include "cold_chain/sealed_message.hpp"

namespace esp_platform {

// AES-256-GCM through the PSA Crypto interface. On the chip that is the library in ESP-IDF, and on a
// laptop the TF-PSA-Crypto that it comes from, so both run this same file.
cold_chain::Aes256Gcm PsaAes256Gcm();

}  // namespace esp_platform
