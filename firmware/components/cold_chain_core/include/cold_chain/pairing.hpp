#pragma once

#include <array>

#include "cold_chain/kit.hpp"
#include "device_kit/radio_keys.hpp"

namespace cold_chain {

using PairingReply = std::array<char, 32>;

// Executes "key <64 hexadecimal digits>", which gives a logger or a gateway its radio key over the USB
// cable. The computer makes a new random key each time, sends it to both boards and forgets it.
//
// The reply is "ok key" with the first bytes of the key's hash, so that the computer can see that
// both boards have the same one. Returns false if the line is another command.
bool ExecutePairing(const char* line, RadioKeys& keys, bool is_gateway, Sha256 sha256,
                    PairingReply& reply);

}  // namespace cold_chain
