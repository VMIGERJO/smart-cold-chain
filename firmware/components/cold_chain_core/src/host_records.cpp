#include "cold_chain/host_records.hpp"

#include <algorithm>

namespace cold_chain {
namespace {

// Storing a record takes a computer a few milliseconds. If it takes longer, the device gets no
// answer in time and asks again a minute later.
constexpr std::uint32_t kAnswerMs = 100;
// Lines that are not the answer, such as an old one, are skipped up to this number.
constexpr int kOtherLines = 5;

constexpr char kDigits[] = "0123456789abcdef";

void Add(Line& line, const char* text) {
    for (; *text != '\0' && line.size < line.text.size(); ++text) {
        line.text[line.size++] = *text;
    }
}

template <std::size_t Size>
void AddHex(Line& line, const std::array<std::uint8_t, Size>& bytes) {
    static_assert(2 * Size < kMaxLine);
    for (const std::uint8_t byte : bytes) {
        const char pair[] = {kDigits[byte >> 4U], kDigits[byte & 0x0FU], '\0'};
        Add(line, pair);
    }
}

bool GetHexDigit(char c, std::uint8_t& out) {
    const char* const end = kDigits + 16;
    const char* const found = std::find(kDigits, end, c);
    out = static_cast<std::uint8_t>(found - kDigits);
    return found != end;
}

// Reads digits from `at`, and moves it past them. Returns false without any, or if the number is too
// large.
bool GetDecimal(const Line& line, std::size_t& at, std::uint32_t& out) {
    const std::size_t start = at;
    std::uint64_t number = 0;
    for (; at < line.size && line.text[at] >= '0' && line.text[at] <= '9'; ++at) {
        number = number * 10 + static_cast<std::uint64_t>(line.text[at] - '0');
        if (number > UINT32_MAX) {
            return false;
        }
    }
    out = static_cast<std::uint32_t>(number);
    return at != start;
}

// Reads "<number> <hash>" from `start` to the end of the line.
bool GetPosition(const Line& line, std::size_t start, ReceivedUpTo& out) {
    std::uint32_t number = 0;
    std::size_t at = start;
    if (!GetDecimal(line, at, number) || at >= line.size || line.text[at] != ' ' ||
        line.size != at + 1 + 2 * out.last_hash.size()) {
        return false;
    }
    ++at;
    for (std::uint8_t& byte : out.last_hash) {
        std::uint8_t high = 0;
        std::uint8_t low = 0;
        if (!GetHexDigit(line.text[at], high) || !GetHexDigit(line.text[at + 1], low)) {
            return false;
        }
        byte = static_cast<std::uint8_t>(high << 4U | low);
        at += 2;
    }
    out.next_sequence = number;
    return true;
}

}  // namespace

bool HostRecords::Ask(const Line& line, const Line& expected, Line& answer) {
    if (!channel_.Send(line)) {
        return false;
    }
    for (int i = 0; i < kOtherLines; ++i) {
        if (!channel_.Receive(answer, kAnswerMs)) {
            return false;
        }
        if (answer.size == 2 && answer.text[0] == 'n' && answer.text[1] == 'o') {
            return false;
        }
        if (answer.size >= expected.size &&
            std::equal(expected.text.begin(), expected.text.begin() + expected.size,
                       answer.text.begin())) {
            return true;
        }
    }
    return false;
}

bool HostRecords::Open(const Trip& trip, const Digest& hash, ReceivedUpTo& position) {
    Line line;
    Add(line, "trip ");
    AddHex(line, EncodeTrip(trip));
    Line expected;
    Add(expected, "at ");
    AddHex(expected, hash);
    Add(expected, " ");
    Line answer;
    ReceivedUpTo found;
    if (!Ask(line, expected, answer) || !GetPosition(answer, expected.size, found)) {
        return false;
    }
    position = found;
    return true;
}

bool HostRecords::Save(const RecordBytes& bytes, const Digest& previous) {
    Line line;
    Add(line, "record ");
    AddHex(line, bytes);
    Add(line, " ");
    AddHex(line, previous);
    Line expected;
    Add(expected, "saved ");
    AddHex(expected, StoredHash(bytes));
    Line answer;
    return Ask(line, expected, answer) && answer.size == expected.size;
}

std::uint32_t HostRecords::UnixSeconds() {
    Line line;
    Add(line, "time");
    Line expected;
    Add(expected, "time ");
    Line answer;
    std::uint32_t seconds = 0;
    std::size_t at = expected.size;
    const bool ok = Ask(line, expected, answer) && GetDecimal(answer, at, seconds) &&
                    at == answer.size;
    return ok ? seconds : 0;
}

}  // namespace cold_chain
