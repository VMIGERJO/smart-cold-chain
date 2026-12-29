#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/record_receiver.hpp"

namespace cold_chain {

// The longest line on the cable, without the line end: a record, its previous hash and a word.
inline constexpr std::size_t kMaxLine = 208;

struct Line {
    std::array<char, kMaxLine> text{};
    std::size_t size = 0;
};

// A connection to a computer that carries lines of text, such as a USB cable.
class LineChannel {
public:
    LineChannel() = default;
    virtual ~LineChannel() = default;
    LineChannel(const LineChannel&) = delete;
    LineChannel& operator=(const LineChannel&) = delete;

    virtual bool Send(const Line& line) = 0;

    // Waits for one line. Returns false if none arrived in time. Drops lines that are too long.
    virtual bool Receive(Line& line, std::uint32_t timeout_ms) = 0;
};

// Lets a computer keep the records that the gateway board receives.
//
//   board:    trip <32 bytes of the trip>
//   computer: at <hash of the trip> <next record needed> <hash of the last record>
//   board:    record <64 bytes of the record> <hash before it>
//   computer: saved <hash of the record>
//   board:    time
//   computer: time <seconds since 1970>
//
// The computer answers "no" to a line that it refuses.
// Bytes and hashes are in hexadecimal. Each answer repeats a hash, so an old answer that comes too
// late is not taken for a new one.
class HostRecords : public ReceivedRecords {
public:
    // `channel` must outlive this.
    explicit HostRecords(LineChannel& channel) : channel_(channel) {}

    bool Open(const Trip& trip, const Digest& hash, ReceivedUpTo& position) override;
    bool Save(const RecordBytes& bytes, const Digest& previous) override;
    std::uint32_t UnixSeconds() override;

private:
    // Sends the line, and waits for an answer that starts with `expected`.
    bool Ask(const Line& line, const Line& expected, Line& answer);

    LineChannel& channel_;
};

}  // namespace cold_chain
