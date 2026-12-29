// Cold chain M3: the gateway ends up with every record (CC-05), within the duty cycle (CC-09).
// The radios are simulated.
#include <gtest/gtest.h>

#include <map>
#include <optional>
#include <random>
#include <set>
#include <tuple>

#include "cold_chain/record_receiver.hpp"
#include "cold_chain/record_sender.hpp"
#include "cold_chain/trip_keeper.hpp"
#include "esp_platform/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_radio.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

constexpr std::uint64_t kSecond = 1'000'000;
constexpr std::uint64_t kMinute = 60 * kSecond;
constexpr std::uint64_t kAllowed = 36 * kSecond;

class SavedRecords : public ReceivedRecords {
public:
    bool Open(const Trip& trip, const Digest& hash, ReceivedUpTo& position) override {
        if (hash != trip_hash) {
            other_trips[trip_hash] = {records, last_hash};
            std::tie(records, last_hash) = other_trips[hash];
            trip_hash = hash;
        }
        trips.push_back(trip);
        if (!records.empty()) {
            position = Position();
        }
        return !full;
    }
    bool Save(const RecordBytes& bytes, const Digest& previous) override {
        Record record;
        if (full || !DecodeRecord(bytes, record)) {
            return false;
        }
        const Digest& expected = records.empty() ? trip_hash : last_hash;
        EXPECT_EQ(previous == expected, record.sequence == Position().next_sequence);
        records.push_back(record);
        last_hash = StoredHash(bytes);
        return true;
    }
    ReceivedUpTo Position() const {
        return records.empty() ? ReceivedUpTo{} : ReceivedUpTo{records.back().sequence + 1, last_hash};
    }

    std::uint32_t UnixSeconds() override { return seconds; }

    std::uint32_t seconds = 0;
    std::vector<Record> records;  // of the open trip
    Digest last_hash{};
    Digest trip_hash{};
    std::map<Digest, std::pair<std::vector<Record>, Digest>> other_trips;
    std::vector<Trip> trips;  // each time that one was opened
    bool full = false;
};

// A device that stores a record every minute, and a gateway.
class Link {
public:
    explicit Link(std::uint32_t seed = 1, std::size_t sectors = 64)
        : flash(sectors * kSectorSize, seed), air(lora, seed) {
        Pair(TestKey(1));
        StartTrip();
        StartGateway();
        air.OnDeviceListens([this] {
            if (receiver) {
                receiver->Listen(0);
            }
        });
    }

    void Pair(const RadioKey& key) {
        for (SimulatedFlash* side : {&device_key_flash, &gateway_key_flash}) {
            RadioKeys keys(*side, HostSha256);
            ASSERT_TRUE(keys.Load());
            ASSERT_TRUE(keys.Change(key, side == &gateway_key_flash));
        }
    }

    // Everything the device or the gateway only remembers is gone.
    void StartDevice() {
        flash.RestorePower();
        sender.reset();
        log.emplace(flash, HostSha256);
        keeper.emplace(trip_flash, *log, HostSha256);
        ASSERT_EQ(keeper->Resume(), TripStatus::kOk);
        device_keys.emplace(device_key_flash, HostSha256);
        ASSERT_TRUE(device_keys->Load());
        seal.emplace(*device_keys, cipher);
        sender.emplace(*log, device_radio, *seal, air, lora);
        sender->SetTrip(keeper->Current(), keeper->Hash());
    }
    void StartTrip() {
        log.emplace(flash, HostSha256);
        keeper.emplace(trip_flash, *log, HostSha256);
        ASSERT_EQ(keeper->Start(MakeTrip()), TripStatus::kOk);
        StartDevice();
    }
    void StartGateway() {
        gateway_keys.emplace(gateway_key_flash, HostSha256);
        ASSERT_TRUE(gateway_keys->Load());
        receiver.emplace(gateway_radio, *gateway_keys, cipher, air, saved, HostSha256, lora);
    }

    // Sends a message that the sender itself would not send, with the key of the device.
    Message SendSealed(const Message& message) {
        Message sealed;
        EXPECT_TRUE(seal->Seal(message, sealed));
        device_radio.Send(sealed);
        return sealed;
    }

    SendStatus Minute() {
        air.Advance(next_minute - air.NowMicros());
        next_minute += kMinute;
        EXPECT_EQ(log->Append(MakeReading(n++)), LogStatus::kOk);
        const SendStatus status = sender->Run();
        EXPECT_LT(air.NowMicros(), next_minute) << "sending took more than a minute";
        return status;
    }
    SendStatus Minutes(int count) {
        SendStatus status = SendStatus::kUpToDate;
        for (int i = 0; i < count; ++i) {
            status = Minute();
        }
        return status;
    }

    // The gateway has exactly the records of the log, in order.
    void ExpectNoGaps() {
        Collector stored;
        ASSERT_EQ(log->ForEach(stored), LogStatus::kOk);
        ASSERT_EQ(saved.records.size(), stored.records.size());
        for (std::size_t i = 0; i < stored.records.size(); ++i) {
            ASSERT_EQ(saved.records[i].sequence, stored.records[i].sequence);
            ASSERT_EQ(saved.records[i].reading, stored.records[i].reading);
        }
    }
    void ExpectWithinDutyCycle() {
        EXPECT_LE(air.BusiestHour(SimulatedAir::kDevice), kAllowed);
        EXPECT_LE(air.BusiestHour(SimulatedAir::kGateway), kAllowed);
    }

    LoraSettings lora;
    SimulatedFlash flash;
    SimulatedFlash trip_flash{2 * kSectorSize, 7};
    SimulatedFlash device_key_flash{2 * kSectorSize, 8};
    SimulatedFlash gateway_key_flash{2 * kSectorSize, 9};
    SimulatedAir air;
    Aes256Gcm cipher = esp_platform::PsaAes256Gcm();
    SimulatedRadio device_radio{air, SimulatedAir::kDevice};
    SimulatedRadio gateway_radio{air, SimulatedAir::kGateway};
    SavedRecords saved;
    std::optional<RecordLog> log;
    std::optional<TripKeeper> keeper;
    std::optional<RadioKeys> device_keys;
    std::optional<RadioKeys> gateway_keys;
    std::optional<DeviceSeal> seal;
    std::optional<RecordSender> sender;
    std::optional<RecordReceiver> receiver;
    std::uint32_t n = 0;
    std::uint64_t next_minute = kMinute;
};

TEST(RadioLink, CC05_EveryRecordArrivesWithinItsMinute) {
    Link link;
    // In its first minute a device has saved enough airtime for its question, but not for a record.
    EXPECT_EQ(link.Minute(), SendStatus::kNoAirtime);
    for (int minute = 2; minute <= 600; ++minute) {
        ASSERT_EQ(link.Minute(), SendStatus::kUpToDate) << minute;
        ASSERT_EQ(link.saved.records.size(), static_cast<std::size_t>(minute));
    }
    link.ExpectNoGaps();
    link.ExpectWithinDutyCycle();
}

// The milestone: an hour without a link, and no gaps after it.
TEST(RadioLink, CC05_CC09_NoGapsAfterAnHourWithoutALink) {
    Link link;
    link.Minutes(120);
    link.air.SetInReach(false);
    EXPECT_EQ(link.Minutes(60), SendStatus::kNoAnswer);
    EXPECT_EQ(link.saved.records.size(), 120U);
    EXPECT_EQ(link.sender->ConfirmedUpTo(), 120U);

    link.air.SetInReach(true);
    // All 61 fit in the airtime that was saved up, so the first minute is enough.
    EXPECT_EQ(link.Minute(), SendStatus::kUpToDate);
    link.ExpectNoGaps();
    EXPECT_EQ(link.saved.records.size(), 181U);
    link.Minutes(120);
    link.ExpectNoGaps();
    link.ExpectWithinDutyCycle();
}

// Too much to send at once, so the duty cycle spreads it out.
TEST(RadioLink, CC05_CC09_CatchesUpAfterADayWithoutALink) {
    Link link;
    link.Minutes(10);
    link.air.SetInReach(false);
    link.Minutes(24 * 60);
    link.air.SetInReach(true);
    EXPECT_EQ(link.Minute(), SendStatus::kNoAirtime);
    int minutes = 1;
    while (link.Minute() != SendStatus::kUpToDate) {
        ++minutes;
        ASSERT_LT(minutes, 24 * 60);
    }
    RecordProperty("minutes_to_catch_up", minutes);
    EXPECT_LT(minutes, 6 * 60);
    link.ExpectNoGaps();
    link.ExpectWithinDutyCycle();
    // The rules allow 36 seconds, and catching up makes good use of them.
    EXPECT_GT(link.air.BusiestHour(SimulatedAir::kDevice), 30 * kSecond);
}

class BadLinks : public ::testing::TestWithParam<std::uint32_t> {};

// Lost and damaged messages in both directions, outages, and restarts on both sides.
TEST_P(BadLinks, CC05_CC09_NoGapsOverABadLink) {
    std::mt19937 random(GetParam());
    Link link(GetParam());
    link.air.SetLoss(0.2);
    link.air.SetCorruption(0.1);
    for (int minute = 0; minute < 1500; ++minute) {
        if (random() % 100 == 0) {
            link.air.SetInReach(random() % 2 == 0);
        }
        if (random() % 100 == 0) {
            ASSERT_NO_FATAL_FAILURE(link.StartDevice());
        }
        if (random() % 100 == 0) {
            link.StartGateway();
        }
        if (random() % 50 == 0) {
            link.air.BreakNextSend();
        }
        link.Minute();
        // At every moment the gateway has the first part of the log, without gaps.
        ASSERT_EQ(link.saved.Position().next_sequence, link.saved.records.size());
        ASSERT_LE(link.sender->ConfirmedUpTo(), link.saved.records.size());
    }
    link.air.SetInReach(true);
    link.air.SetLoss(0);
    link.air.SetCorruption(0);
    int minutes = 0;
    while (link.Minute() != SendStatus::kUpToDate) {
        ASSERT_LT(++minutes, 1500);
    }
    link.ExpectNoGaps();
    link.ExpectWithinDutyCycle();
}

INSTANTIATE_TEST_SUITE_P(Seeds, BadLinks, ::testing::Range(1U, 21U));

// The power fails while a record is being stored. The reading never reached the gateway, because
// only stored records are sent.
TEST(RadioLink, CC05_PowerCutsLeaveNoGaps) {
    std::mt19937 random(1);
    Link link;
    for (int cut = 0; cut < 100; ++cut) {
        link.Minutes(3);
        link.air.Advance(kMinute / 2);
        link.next_minute += kMinute;
        link.flash.CutPowerAfter(random() % (kRecordSize + 1));
        EXPECT_THROW(link.log->Append(MakeReading(link.n++)), PowerCut);
        ASSERT_NO_FATAL_FAILURE(link.StartDevice());
    }
    link.Minutes(5);
    link.ExpectNoGaps();
    link.ExpectWithinDutyCycle();
}

TEST(RadioLink, CC05_GatewayThatCannotSaveConfirmsNothing) {
    Link link;
    link.Minutes(5);
    link.saved.full = true;
    EXPECT_NE(link.Minutes(20), SendStatus::kUpToDate);
    EXPECT_EQ(link.sender->ConfirmedUpTo(), 5U);
    link.saved.full = false;
    // The attempts used up the airtime, so it takes a while.
    EXPECT_EQ(link.Minutes(30), SendStatus::kUpToDate);
    link.ExpectNoGaps();
    link.ExpectWithinDutyCycle();
}

// For example after the gateway was replaced.
TEST(RadioLink, CC05_GatewayThatLostEverythingGetsItAgain) {
    Link link;
    link.Minutes(50);
    link.saved.records.clear();
    link.StartGateway();
    link.Minutes(5);
    link.ExpectNoGaps();
    link.ExpectWithinDutyCycle();
}

// A damaged record cannot be sent. The rest must still arrive, and the gap must be visible.
TEST(RadioLink, CC05_DamagedRecordsLeaveAVisibleGap) {
    Link link;
    link.Minutes(5);
    link.air.SetInReach(false);
    link.Minutes(20);
    link.flash.FlipBit(10 * kRecordSize + 20, 0);           // data: only record 10 is lost
    link.flash.FlipBit(15 * kRecordSize + kHashOffset, 0);  // hash: record 16 is lost as well
    link.air.SetInReach(true);
    EXPECT_EQ(link.Minutes(3), SendStatus::kUpToDate);
    link.ExpectNoGaps();  // compared with what the log still has
    std::vector<std::uint32_t> missing;
    std::uint32_t expected = 0;
    for (const Record& record : link.saved.records) {
        for (; expected < record.sequence; ++expected) {
            missing.push_back(expected);
        }
        ++expected;
    }
    EXPECT_EQ(missing, (std::vector<std::uint32_t>{10, 15, 16}));
}

// The gateway has a record that was damaged in the device afterwards.
TEST(RadioLink, CC05_DamageAfterSendingDoesNotStopTheLink) {
    for (const std::size_t offset : {std::size_t{20}, kHashOffset}) {
        Link link;
        link.Minutes(10);
        link.air.SetInReach(false);
        link.Minutes(5);
        link.flash.FlipBit(9 * kRecordSize + offset, 0);
        ASSERT_NO_FATAL_FAILURE(link.StartDevice());
        link.air.SetInReach(true);
        EXPECT_EQ(link.Minutes(3), SendStatus::kUpToDate);
        EXPECT_EQ(link.saved.records[9].reading, MakeReading(9));
        EXPECT_EQ(link.saved.records.back().sequence, 17U);
        EXPECT_EQ(link.saved.records.size(), offset == kHashOffset ? 17U : 18U);
    }
}

// The log alone cannot tell a damaged last record from an unfinished write. The gateway can.
TEST(RadioLink, CC05_NoticesThatTheLastRecordDisappeared) {
    Link link;
    link.Minutes(10);
    link.flash.FlipBit(9 * kRecordSize, 0);
    ASSERT_NO_FATAL_FAILURE(link.StartDevice());
    link.air.Advance(kMinute);
    EXPECT_EQ(link.sender->Run(), SendStatus::kDisagrees);
    link.next_minute += 2 * kMinute;
    EXPECT_EQ(link.Minutes(5), SendStatus::kDisagrees);
    EXPECT_EQ(link.saved.records.size(), 10U);
}

// After an erase the numbers start at zero again, but the trip is another one.
TEST(RadioLink, CC05_ANewTripIsSentAndTheOldOneStays) {
    Link link;
    link.Minutes(10);
    EXPECT_TRUE(link.sender->AllConfirmed());
    const Digest first_trip = link.keeper->Hash();
    link.n = 500;
    ASSERT_NO_FATAL_FAILURE(link.StartTrip());
    EXPECT_EQ(link.Minutes(5), SendStatus::kUpToDate);
    link.ExpectNoGaps();
    EXPECT_EQ(link.saved.records.size(), 5U);
    EXPECT_EQ(link.saved.records[0].reading, MakeReading(500));
    EXPECT_EQ(link.saved.trips.back(), link.keeper->Current());
    EXPECT_EQ(link.saved.trips.back().number, 2U);
    const auto& old_records = link.saved.other_trips[first_trip].first;
    ASSERT_EQ(old_records.size(), 10U);
    EXPECT_EQ(old_records[9].reading, MakeReading(9));
}

// The log is erased, but the device still thinks that it is on the same trip.
TEST(RadioLink, CC05_NoticesALogThatDisappeared) {
    Link link;
    link.Minutes(10);
    ASSERT_EQ(link.log->EraseAll(), LogStatus::kOk);
    ASSERT_NO_FATAL_FAILURE(link.StartDevice());
    EXPECT_EQ(link.Minutes(5), SendStatus::kDisagrees);
    EXPECT_EQ(link.saved.records.size(), 10U);
}

TEST(RadioLink, CC05_KnowsWhetherErasingWouldLoseRecords) {
    Link link;
    link.Minutes(3);
    EXPECT_TRUE(link.sender->AllConfirmed());
    link.air.SetInReach(false);
    link.Minutes(1);
    EXPECT_FALSE(link.sender->AllConfirmed());
    // After a restart it doesn't know, so it must not say yes.
    ASSERT_NO_FATAL_FAILURE(link.StartDevice());
    EXPECT_FALSE(link.sender->AllConfirmed());
    link.air.SetInReach(true);
    link.Minutes(2);
    EXPECT_TRUE(link.sender->AllConfirmed());
}

// A gateway that starts again has no trip open, and refuses records until it hears which one it is.
TEST(RadioLink, CC05_RestartedGatewayOpensTheTripAgain) {
    Link link;
    link.Minutes(5);
    link.StartGateway();
    EXPECT_EQ(link.Minute(), SendStatus::kNoAnswer);
    EXPECT_EQ(link.saved.records.size(), 5U);
    EXPECT_EQ(link.Minute(), SendStatus::kUpToDate);
    link.ExpectNoGaps();
}

// Several devices can share the frequency, so both sides hear messages that are not for them.
TEST(RadioLink, CC05_IgnoresAnotherPair) {
    Link link;
    Link other(2);
    other.Pair(TestKey(2));
    ASSERT_NO_FATAL_FAILURE(other.StartDevice());
    link.Minutes(2);
    const std::size_t before = link.air.Transmissions().size();
    Message foreign;
    ASSERT_TRUE(other.seal->Seal(
        Encode(Question{other.keeper->Current(), TagOf(other.keeper->Hash())}), foreign));
    link.device_radio.Send(foreign);
    EXPECT_FALSE(link.receiver->Listen(0));
    EXPECT_EQ(link.air.Transmissions().size(), before + 1) << "the gateway answered";

    // The device hears only an answer that was meant for another device.
    link.air.OnDeviceListens([&link, &foreign] {
        Message ignored;
        link.gateway_radio.Receive(ignored, 0);
        foreign.bytes[0] = 0x32;
        link.gateway_radio.Send(foreign);
    });
    EXPECT_EQ(link.Minute(), SendStatus::kNoAnswer);
    EXPECT_EQ(link.sender->ConfirmedUpTo(), 2U);
}

TEST(RadioLink, CC05_SendsNothingWithoutAKey) {
    Link link;
    link.device_key_flash.EraseSector(0);
    ASSERT_NO_FATAL_FAILURE(link.StartDevice());
    EXPECT_EQ(link.Minutes(5), SendStatus::kNoKey);
    EXPECT_TRUE(link.air.Transmissions().empty());
    link.Pair(TestKey(2));
    ASSERT_NO_FATAL_FAILURE(link.StartDevice());
    link.StartGateway();
    EXPECT_EQ(link.Minutes(5), SendStatus::kUpToDate);
    link.ExpectNoGaps();
}

// Someone records everything that is in the air, and sends it again at every later moment.
TEST(RadioLink, CC05_RecordedMessagesDoNothing) {
    Link link;
    std::vector<Message> recorded;
    link.air.OnSend([&recorded](const Message& message) { recorded.push_back(message); });
    link.Minutes(20);
    link.air.OnSend(nullptr);
    ASSERT_GE(recorded.size(), 40U);
    for (const bool restarted : {false, true}) {
        if (restarted) {
            link.StartGateway();
        }
        const std::size_t before = link.air.Transmissions().size();
        for (const Message& message : recorded) {
            link.device_radio.Send(message);
            EXPECT_FALSE(link.receiver->Listen(0));
        }
        EXPECT_EQ(link.air.Transmissions().size(), before + recorded.size()) << "an answer";
        EXPECT_EQ(link.saved.records.size(), 20U);
        link.air.Advance(kMinute);
        link.next_minute += kMinute;
    }
    link.Minutes(3);
    link.ExpectNoGaps();
}

// Under one key, no number may ever be used for two different messages. A nonce is the direction
// and the number, so this looks at what the cipher itself was asked to do.
TEST(RadioLink, CC05_NoNonceIsEverUsedTwice) {
    static std::set<std::pair<RadioKey, Nonce>> used;
    static bool twice;
    used.clear();
    twice = false;
    Link link(3);
    link.cipher.seal = [](const RadioKey& key, const Nonce& nonce, const std::uint8_t* extra,
                          std::size_t extra_size, const std::uint8_t* in, std::size_t size,
                          std::uint8_t* out) {
        twice = twice || !used.insert({key, nonce}).second;
        return esp_platform::PsaAes256Gcm().seal(key, nonce, extra, extra_size, in, size, out);
    };
    ASSERT_NO_FATAL_FAILURE(link.StartDevice());
    link.StartGateway();
    std::vector<Message> recorded;
    link.air.OnSend([&recorded](const Message& message) { recorded.push_back(message); });
    link.air.SetLoss(0.2);
    link.air.SetCorruption(0.1);
    std::mt19937 random(3);
    for (int minute = 0; minute < 3'000; ++minute) {
        if (random() % 40 == 0) {
            ASSERT_NO_FATAL_FAILURE(link.StartDevice());
        }
        if (random() % 40 == 0) {
            link.StartGateway();
        }
        link.Minute();
        if (!recorded.empty() && random() % 5 == 0) {
            const Message again = recorded[random() % recorded.size()];
            link.device_radio.Send(again);
            link.receiver->Listen(0);
        }
        ASSERT_FALSE(twice) << minute;
    }
    EXPECT_GT(used.size(), 5'000U);
}

// The log still holds records of the firmware before the lid and the battery.
TEST(RadioLink, CC05_RecordsOfVersion3KeepTheirHash) {
    Link link;
    link.air.SetInReach(false);
    Digest previous = link.keeper->Hash();
    for (std::uint32_t n = 0; n < 3; ++n) {
        Record old{n, MakeReading(n), 3};
        old.reading.lid = Lid::kUnknown;
        old.reading.battery = kBatteryNotMeasured;
        old.reading.battery_is_low = false;
        RecordBytes bytes{};
        ASSERT_TRUE(EncodeRecord(old, previous, HostSha256, bytes));
        ASSERT_TRUE(link.flash.Write(n * kRecordSize, bytes.data(), bytes.size()));
        previous = StoredHash(bytes);
    }
    ASSERT_NO_FATAL_FAILURE(link.StartDevice());
    link.n = 3;
    link.air.SetInReach(true);
    link.Minutes(4);
    link.ExpectNoGaps();
    ASSERT_EQ(link.saved.records.size(), 7U);
    EXPECT_EQ(link.saved.records[2].version, 3);
    EXPECT_EQ(link.saved.records[3].version, 4);
}

TEST(RadioLink, CC05_IgnoresAQuestionThatDoesNotMatchItsHash) {
    Link link;
    Question question{link.keeper->Current(), TagOf(link.keeper->Hash())};
    question.trip.limits.high += 1;
    link.SendSealed(Encode(question));
    EXPECT_FALSE(link.receiver->Listen(1000));
    EXPECT_TRUE(link.saved.trips.empty());
}

TEST(RadioLink, CC05_GatewayAnswersOldRecordsWithItsPosition) {
    Link link;
    link.Minutes(5);
    RecordsMessage records;
    records.records[0] = {0, MakeReading(0)};
    records.count = 1;
    link.SendSealed(Encode(records));
    EXPECT_TRUE(link.receiver->Listen(0));
    EXPECT_EQ(link.saved.records.size(), 5U);

    link.air.OnDeviceListens(nullptr);
    Message sealed;
    Message message;
    Confirmation confirmation;
    ASSERT_TRUE(link.device_radio.Receive(sealed, 0));
    ASSERT_TRUE(link.seal->Open(sealed, message));
    ASSERT_TRUE(Decode(message, confirmation));
    EXPECT_EQ(confirmation.expected, 5U);
}

TEST(RadioLink, CC06_AQuestionAlsoTellsTheTime) {
    Link link;
    link.saved.seconds = 1'900'000'000;
    link.Minutes(1);
    EXPECT_EQ(link.sender->TakeTime(), 1'900'000'000U);
    EXPECT_EQ(link.sender->TakeTime(), 0U) << "told once";
    link.Minutes(3);
    EXPECT_EQ(link.sender->TakeTime(), 0U) << "nothing was asked";
}

// The gateway has a duty cycle of its own. Here it gets a question every second.
TEST(RadioLink, CC09_GatewayStopsAnsweringBeforeItsLimit) {
    Link link;
    for (int second = 0; second < 2 * 3600; ++second) {
        link.air.Advance(kSecond);
        link.SendSealed(Encode(Question{link.keeper->Current(), TagOf(link.keeper->Hash())}));
        EXPECT_TRUE(link.receiver->Listen(0));
    }
    EXPECT_LE(link.air.BusiestHour(SimulatedAir::kGateway), kAllowed);
    EXPECT_GT(link.air.BusiestHour(SimulatedAir::kGateway), kAllowed / 2);
}

TEST(RadioLink, ReportsABrokenRadioAndAnUnreadableLog) {
    Link link;
    link.Minutes(10);  // saves airtime for the attempts that fail
    link.air.BreakNextSend();
    EXPECT_EQ(link.Minute(), SendStatus::kRadioError);
    EXPECT_EQ(link.Minute(), SendStatus::kUpToDate);
    link.air.SetInReach(false);
    link.Minutes(1);
    link.air.SetInReach(true);
    link.air.Advance(kMinute);
    link.flash.FailNextRead();
    EXPECT_EQ(link.sender->Run(), SendStatus::kLogError);
    EXPECT_EQ(link.sender->Run(), SendStatus::kUpToDate);
    link.ExpectNoGaps();
}

}  // namespace
