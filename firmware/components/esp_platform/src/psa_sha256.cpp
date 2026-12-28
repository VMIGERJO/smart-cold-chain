#include "esp_platform/psa_sha256.hpp"

#include "psa/crypto.h"

namespace esp_platform {

bool PsaSha256(const std::uint8_t* data, std::size_t size, cold_chain::Digest& out) {
    std::size_t written = 0;
    return psa_crypto_init() == PSA_SUCCESS &&
           psa_hash_compute(PSA_ALG_SHA_256, data, size, out.data(), out.size(), &written) ==
               PSA_SUCCESS &&
           written == out.size();
}

}  // namespace esp_platform
