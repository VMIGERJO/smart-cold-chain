#include "sha256_host.hpp"

#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>

bool HostSha256(const std::uint8_t* data, std::size_t size, cold_chain::Digest& out) {
    return CC_SHA256(data, static_cast<CC_LONG>(size), out.data()) != nullptr;
}
#else
#include <openssl/evp.h>

bool HostSha256(const std::uint8_t* data, std::size_t size, cold_chain::Digest& out) {
    unsigned int written = 0;
    return EVP_Digest(data, size, out.data(), &written, EVP_sha256(), nullptr) == 1 &&
           written == out.size();
}
#endif
