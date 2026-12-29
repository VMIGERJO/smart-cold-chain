// Cold chain M4: the gateway board hands records to a computer, one line of text each (CC-05).
#include "cold_chain/host_records.hpp"

#include <gtest/gtest.h>

#include <deque>
#include <string>

#include "cold_chain/line_reader.hpp"
#include "sha256_host.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

class FakeComputer : public LineChannel {
public:
    bool Send(const Line& line) override {
        sent.emplace_back(line.text.data(), line.size);
        return connected;
    }
    bool Receive(Line& line, std::uint32_t) override {
        if (answers.empty()) {
            return false;
        }
        line.size = answers.front().copy(line.text.data(), line.text.size());
        answers.pop_front();
        return true;
    }

    bool connected = true;
    std::vector<std::string> sent;
    std::deque<std::string> answers;
};

template <std::size_t Size>
std::string Hex(const std::array<std::uint8_t, Size>& bytes) {
    std::string text;
    for (const std::uint8_t byte : bytes) {
        text += "0123456789abcdef"[byte / 16];
        text += "0123456789abcdef"[byte % 16];
    }
    return text;
}

class HostRecordsTest : public ::testing::Test {
protected:
    void SetUp() override {
        trip.number = 3;
        ASSERT_TRUE(HashTrip(trip, HostSha256, hash));
        ASSERT_TRUE(EncodeRecord({0, MakeReading(0)}, hash, HostSha256, record));
        last.fill(0x5A);
    }

    Trip trip = MakeTrip();
    Digest hash{};
    Digest last{};
    RecordBytes record{};
    FakeComputer computer;
    HostRecords records{computer};
    ReceivedUpTo position;
};

TEST_F(HostRecordsTest, CC05_AsksTheComputerHowFarItIs) {
    computer.answers = {"at " + Hex(hash) + " 4294967295 " + Hex(last)};
    ASSERT_TRUE(records.Open(trip, hash, position));
    EXPECT_EQ(computer.sent, std::vector<std::string>{"trip " + Hex(EncodeTrip(trip))});
    EXPECT_EQ(position.next_sequence, 4294967295U);
    EXPECT_EQ(position.last_hash, last);
}

TEST_F(HostRecordsTest, CC05_ConfirmsOnlyWhatTheComputerSaved) {
    const std::string saved = "saved " + Hex(StoredHash(record));
    computer.answers = {saved};
    EXPECT_TRUE(records.Save(record, hash));
    EXPECT_EQ(computer.sent, std::vector<std::string>{"record " + Hex(record) + " " + Hex(hash)});

    EXPECT_FALSE(records.Save(record, hash)) << "no answer";
    computer.answers = {"saved " + Hex(last)};
    EXPECT_FALSE(records.Save(record, hash)) << "another record";
    computer.answers = {saved + "0"};
    EXPECT_FALSE(records.Save(record, hash)) << "too long";
    computer.answers = {saved.substr(0, saved.size() - 1)};
    EXPECT_FALSE(records.Save(record, hash)) << "too short";
    computer.answers = {saved};
    computer.connected = false;
    EXPECT_FALSE(records.Save(record, hash)) << "cable out";
}

TEST_F(HostRecordsTest, CC05_SkipsAnswersThatCameTooLate) {
    computer.answers = {"at " + Hex(last) + " 7 " + Hex(last), "",
                        "saved " + Hex(StoredHash(record))};
    EXPECT_TRUE(records.Save(record, hash));
}

TEST_F(HostRecordsTest, CC05_ANoEndsTheQuestion) {
    computer.answers = {"no", "saved " + Hex(StoredHash(record))};
    EXPECT_FALSE(records.Save(record, hash));
    EXPECT_EQ(computer.answers.size(), 1U);
}

TEST_F(HostRecordsTest, CC05_RefusesAPositionThatIsNotComplete) {
    const std::string start = "at " + Hex(hash) + " ";
    for (const std::string& end :
         {std::string(), std::string("5"), std::string("5 "), " " + Hex(last),
          "4294967296 " + Hex(last), "99999999999999999999999 " + Hex(last), "-1 " + Hex(last),
          "5 " + Hex(last) + "0", "5 " + Hex(last).substr(1), "5 g" + Hex(last).substr(1),
          "5 " + Hex(last).substr(1) + "G"}) {
        computer.answers = {start + end};
        position = {42, hash};
        EXPECT_FALSE(records.Open(trip, hash, position)) << end;
        EXPECT_EQ(position.next_sequence, 42U);
    }
}

TEST_F(HostRecordsTest, CC06_AsksTheComputerForTheTime) {
    computer.answers = {"time 1900000000"};
    EXPECT_EQ(records.UnixSeconds(), 1'900'000'000U);
    EXPECT_EQ(computer.sent, std::vector<std::string>{"time"});
    for (const std::string answer : {"time", "time ", "time 12x", "time 4294967296", "no"}) {
        computer.answers = {answer};
        EXPECT_EQ(records.UnixSeconds(), 0U) << answer;
    }
    computer.answers.clear();
    EXPECT_EQ(records.UnixSeconds(), 0U);
}

TEST(LineReader, PutsLinesTogether) {
    LineReader reader;
    std::vector<std::string> lines;
    const std::string longest(kMaxLine, 'x');
    for (const char character : "one\r\n\n" + longest + "\n" + longest + "y\ntwo\nrest") {
        Line line;
        if (reader.Add(character, line)) {
            lines.emplace_back(line.text.data(), line.size);
        }
    }
    EXPECT_EQ(lines, (std::vector<std::string>{"one", "", longest, "two"}));
}

}  // namespace
