#include "cold_chain/pairing.hpp"

#include <cstdio>
#include <cstring>

#include "hex.hpp"

namespace cold_chain {

bool ExecutePairing(const char* line, RadioKeys& keys, bool is_gateway, Sha256 sha256,
                    PairingReply& reply) {
    constexpr char kCommand[] = "key ";
    constexpr std::size_t kCommandSize = sizeof(kCommand) - 1;
    RadioKey key{};
    if (std::strncmp(line, kCommand, kCommandSize) != 0 ||
        std::strlen(line) != kCommandSize + 2 * key.size() || !GetHex(line + kCommandSize, key)) {
        return false;
    }
    Digest hash{};
    if (!sha256(key.data(), key.size(), hash) || !keys.Change(key, is_gateway)) {
        std::snprintf(reply.data(), reply.size(), "%s", "not saved");
        return true;
    }
    std::snprintf(reply.data(), reply.size(), "ok key %02x%02x%02x%02x", hash[0], hash[1], hash[2],
                  hash[3]);
    return true;
}

}  // namespace cold_chain
