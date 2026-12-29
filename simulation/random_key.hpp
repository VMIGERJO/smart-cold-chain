#pragma once

#include <random>

#include "cold_chain/radio_keys.hpp"

// A radio key for one simulated trip. Nobody keeps it.
inline cold_chain::RadioKey RandomKey() {
    std::random_device random;
    cold_chain::RadioKey key;
    for (std::uint8_t& byte : key) {
        byte = static_cast<std::uint8_t>(random());
    }
    return key;
}
