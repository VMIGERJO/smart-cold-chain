#pragma once

#include <random>

#include "device_kit/radio_keys.hpp"

// A radio key for one simulated trip. Nobody keeps it.
inline device_kit::RadioKey RandomKey() {
    std::random_device random;
    device_kit::RadioKey key;
    for (std::uint8_t& byte : key) {
        byte = static_cast<std::uint8_t>(random());
    }
    return key;
}
