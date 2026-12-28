#pragma once

#include "cold_chain/record.hpp"

// SHA-256 from the operating system's crypto library.
bool HostSha256(const std::uint8_t* data, std::size_t size, cold_chain::Digest& out);
