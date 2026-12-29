#include "esp_platform/psa_aes_gcm.hpp"

#include "psa/crypto.h"

namespace esp_platform {
namespace {

using cold_chain::kSealTagSize;
using cold_chain::Nonce;
using cold_chain::RadioKey;

// A key inside the library, for as long as one message takes.
class LoadedKey {
public:
    LoadedKey(const RadioKey& key, psa_key_usage_t usage) {
        psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_type(&attributes, PSA_KEY_TYPE_AES);
        psa_set_key_bits(&attributes, 8 * key.size());
        psa_set_key_algorithm(&attributes, PSA_ALG_GCM);
        psa_set_key_usage_flags(&attributes, usage);
        loaded_ = psa_crypto_init() == PSA_SUCCESS &&
                  psa_import_key(&attributes, key.data(), key.size(), &id_) == PSA_SUCCESS;
    }
    ~LoadedKey() {
        if (loaded_) {
            psa_destroy_key(id_);
        }
    }
    LoadedKey(const LoadedKey&) = delete;
    LoadedKey& operator=(const LoadedKey&) = delete;

    bool Loaded() const { return loaded_; }
    psa_key_id_t Id() const { return id_; }

private:
    psa_key_id_t id_ = PSA_KEY_ID_NULL;
    bool loaded_ = false;
};

bool Seal(const RadioKey& key, const Nonce& nonce, const std::uint8_t* extra,
          std::size_t extra_size, const std::uint8_t* in, std::size_t size, std::uint8_t* out) {
    const LoadedKey loaded(key, PSA_KEY_USAGE_ENCRYPT);
    std::size_t written = 0;
    return loaded.Loaded() &&
           psa_aead_encrypt(loaded.Id(), PSA_ALG_GCM, nonce.data(), nonce.size(), extra, extra_size,
                            in, size, out, size + kSealTagSize, &written) == PSA_SUCCESS &&
           written == size + kSealTagSize;
}

bool Open(const RadioKey& key, const Nonce& nonce, const std::uint8_t* extra,
          std::size_t extra_size, const std::uint8_t* in, std::size_t size, std::uint8_t* out) {
    if (size < kSealTagSize) {
        return false;
    }
    const LoadedKey loaded(key, PSA_KEY_USAGE_DECRYPT);
    std::size_t written = 0;
    return loaded.Loaded() &&
           psa_aead_decrypt(loaded.Id(), PSA_ALG_GCM, nonce.data(), nonce.size(), extra, extra_size,
                            in, size, out, size - kSealTagSize, &written) == PSA_SUCCESS &&
           written == size - kSealTagSize;
}

}  // namespace

cold_chain::Aes256Gcm PsaAes256Gcm() { return {Seal, Open}; }

}  // namespace esp_platform
