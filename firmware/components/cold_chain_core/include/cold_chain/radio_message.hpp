#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/record.hpp"
#include "cold_chain/trip.hpp"
#include "device_kit/radio.hpp"

// What the logger and the gateway say to each other. DeviceSeal and GatewaySeal encrypt it, so
// these messages never travel as they are here.
namespace cold_chain {

// The start of a record's hash. Because every hash covers the one before it, two sides with the
// same tag hold the same records up to that point.
using HashTag = std::array<std::uint8_t, 8>;

HashTag TagOf(const Digest& hash);

// How many records fit in one message without making it take much longer than a second.
inline constexpr std::size_t kRecordsPerMessage = 10;

// From the device: this is my trip. Which record do you need?
struct Question {
    Trip trip;
    HashTag trip_tag{};  // of the hash of the trip, so that a damaged message is noticed
};

// From the device: consecutive records, oldest first.
//
// The device is not in the message, because its key and the trip that it asked about already tell
// which one it is. After Decode the records have device 0.
struct RecordsMessage {
    // The next record that the gateway was waiting for. Usually the first one in this message. If
    // it is lower, the records between were damaged in the device and nobody can send them.
    std::uint32_t expected = 0;
    // The hash that the first record is linked to. Only travels along if records are missing,
    // because otherwise the gateway already has it.
    Digest previous{};
    std::array<Record, kRecordsPerMessage> records;
    std::size_t count = 0;
    HashTag last_tag{};  // of the last record in this message
};

// From the gateway: I have everything before `expected`, and `last_tag` is of the last one.
struct Confirmation {
    std::uint32_t expected = 0;
    HashTag last_tag{};
    // What time it is, so that a device that lost its clock can set it. 0 if the gateway doesn't
    // know, or was not asked a question.
    std::uint32_t unix_seconds = 0;
};

Message Encode(const Question& question);
// The records must be consecutive, of record version 3 or higher, and 1 to kRecordsPerMessage in number.
Message Encode(const RecordsMessage& records);
Message Encode(const Confirmation& confirmation);

// Return false if this is not a whole message of that kind. They don't compare any hashes.
bool Decode(const Message& message, Question& out);
bool Decode(const Message& message, RecordsMessage& out);
bool Decode(const Message& message, Confirmation& out);

}  // namespace cold_chain
