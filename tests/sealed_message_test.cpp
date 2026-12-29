// The encryption of the radio messages (CC-05, CC-06): what gets through, and what doesn't.
#include "cold_chain/sealed_message.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "esp_platform/psa_aes_gcm.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

std::vector<std::uint8_t> Bytes(const std::string& hex) {
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        bytes.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
    }
    return bytes;
}

// Test case 16 of McGrew and Viega, "The Galois/Counter Mode of Operation". The library should not
// be trusted because it agrees with itself.
TEST(Aes256Gcm, CC05_MatchesAPublishedExample) {
    RadioKey key{};
    Nonce nonce{};
    const auto key_bytes =
        Bytes("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308");
    const auto nonce_bytes = Bytes("cafebabefacedbaddecaf888");
    std::copy(key_bytes.begin(), key_bytes.end(), key.begin());
    std::copy(nonce_bytes.begin(), nonce_bytes.end(), nonce.begin());
    const auto extra = Bytes("feedfacedeadbeeffeedfacedeadbeefabaddad2");
    const auto plain = Bytes(
        "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
        "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39");
    const auto sealed = Bytes(
        "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
        "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662"
        "76fc6ece0f4e1768cddf8853bb2d551b");
    const Aes256Gcm cipher = esp_platform::PsaAes256Gcm();
    std::vector<std::uint8_t> out(sealed.size());
    ASSERT_TRUE(cipher.seal(key, nonce, extra.data(), extra.size(), plain.data(), plain.size(),
                            out.data()));
    EXPECT_EQ(out, sealed);
    std::vector<std::uint8_t> opened(plain.size());
    ASSERT_TRUE(cipher.open(key, nonce, extra.data(), extra.size(), sealed.data(), sealed.size(),
                            opened.data()));
    EXPECT_EQ(opened, plain);
}

class SealedMessage : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(device_keys.Load());
        ASSERT_TRUE(gateway_keys.Load());
        ASSERT_TRUE(device_keys.Change(TestKey(1), false));
        ASSERT_TRUE(gateway_keys.Change(TestKey(1), true));
    }
    static Message Text(const std::string& text) {
        Message message;
        message.size = text.copy(reinterpret_cast<char*>(message.bytes.data()), kMaxMessageSize);
        return message;
    }
    static std::string Text(const Message& message) {
        return {message.bytes.begin(), message.bytes.begin() + message.size};
    }
    Message Sealed(const std::string& text) {
        Message sealed;
        EXPECT_TRUE(device.Seal(Text(text), sealed));
        return sealed;
    }

    SimulatedFlash device_flash{2 * kSectorSize, 1};
    SimulatedFlash gateway_flash{2 * kSectorSize, 2};
    RadioKeys device_keys{device_flash, HostSha256};
    RadioKeys gateway_keys{gateway_flash, HostSha256};
    Aes256Gcm cipher = esp_platform::PsaAes256Gcm();
    DeviceSeal device{device_keys, cipher};
    GatewaySeal gateway{gateway_keys, cipher};
    Message opened;
};

TEST_F(SealedMessage, CC05_MessageAndAnswerArrive) {
    const Message sealed = Sealed("load 4.25");
    EXPECT_EQ(sealed.size, 9 + kSealedSize);
    EXPECT_EQ(Text(sealed).find("load"), std::string::npos);
    ASSERT_TRUE(gateway.Open(sealed, opened));
    EXPECT_EQ(Text(opened), "load 4.25");

    Message answer;
    ASSERT_TRUE(gateway.Seal(Text("saved"), answer));
    EXPECT_EQ(answer.size, 5 + kSealedAnswerSize);
    ASSERT_TRUE(device.Open(answer, opened));
    EXPECT_EQ(Text(opened), "saved");
    EXPECT_FALSE(device.Open(answer, opened)) << "once";
}

TEST_F(SealedMessage, CC05_TheSameTextNeverLooksTheSame) {
    EXPECT_NE(Text(Sealed("load 4.25")), Text(Sealed("load 4.25")));
}

TEST_F(SealedMessage, CC06_NoticesEveryChangedBitAndEveryLength) {
    const Message sealed = Sealed("load 4.25");
    for (std::size_t bit = 0; bit < 8 * sealed.size; ++bit) {
        Message changed = sealed;
        changed.bytes[bit / 8] = static_cast<std::uint8_t>(changed.bytes[bit / 8] ^ 1U << bit % 8);
        EXPECT_FALSE(gateway.Open(changed, opened)) << bit;
    }
    for (std::size_t size = 0; size <= kMaxMessageSize; ++size) {
        Message changed = sealed;
        changed.size = size;
        EXPECT_EQ(size != sealed.size && gateway.Open(changed, opened), false) << size;
    }
    ASSERT_TRUE(gateway.Open(sealed, opened)) << "the refused ones did no harm";

    Message answer;
    ASSERT_TRUE(gateway.Seal(Text("saved"), answer));
    for (std::size_t bit = 0; bit < 8 * answer.size; ++bit) {
        Message changed = answer;
        changed.bytes[bit / 8] = static_cast<std::uint8_t>(changed.bytes[bit / 8] ^ 1U << bit % 8);
        EXPECT_FALSE(device.Open(changed, opened)) << bit;
    }
    EXPECT_TRUE(device.Open(answer, opened));
}

TEST_F(SealedMessage, CC05_RefusesAMessageThatSomeoneRecorded) {
    const Message first = Sealed("one");
    const Message second = Sealed("two");
    ASSERT_TRUE(gateway.Open(second, opened));
    EXPECT_FALSE(gateway.Open(second, opened)) << "again";
    EXPECT_FALSE(gateway.Open(first, opened)) << "too late";
}

TEST_F(SealedMessage, CC05_AnswersOncePerMessage) {
    Message answer;
    EXPECT_FALSE(gateway.Seal(Text("saved"), answer)) << "nothing was asked";
    ASSERT_TRUE(gateway.Open(Sealed("one"), opened));
    EXPECT_TRUE(gateway.Seal(Text("saved"), answer));
    EXPECT_FALSE(gateway.Seal(Text("saved"), answer));
}

TEST_F(SealedMessage, CC05_TheLoggerTakesOnlyTheAnswerToItsLastMessage) {
    Message old_answer;
    ASSERT_TRUE(gateway.Open(Sealed("one"), opened));
    ASSERT_TRUE(gateway.Seal(Text("saved"), old_answer));
    const Message second = Sealed("two");
    EXPECT_FALSE(device.Open(old_answer, opened));
    EXPECT_FALSE(device.Open(second, opened)) << "its own message, sent back";
    Message answer;
    ASSERT_TRUE(gateway.Open(second, opened));
    ASSERT_TRUE(gateway.Seal(Text("saved"), answer));
    EXPECT_TRUE(device.Open(answer, opened));
}

TEST_F(SealedMessage, CC05_AnotherKeyIsAnotherPair) {
    ASSERT_TRUE(gateway_keys.Change(TestKey(2), true));
    GatewaySeal other(gateway_keys, cipher);
    EXPECT_FALSE(other.Open(Sealed("one"), opened));
}

TEST_F(SealedMessage, CC05_NumbersGoOnAfterARestartOfTheLogger) {
    const Message before = Sealed("one");
    ASSERT_TRUE(gateway.Open(before, opened));
    RadioKeys keys(device_flash, HostSha256);
    ASSERT_TRUE(keys.Load());
    DeviceSeal restarted(keys, cipher);
    Message sealed;
    ASSERT_TRUE(restarted.Seal(Text("one"), sealed));
    EXPECT_NE(Text(sealed), Text(before));
    EXPECT_TRUE(gateway.Open(sealed, opened));
    EXPECT_FALSE(gateway.Open(before, opened));
}

TEST_F(SealedMessage, CC05_ARestartedGatewayStillRefusesWhatItAnswered) {
    const Message question = Sealed("one");
    ASSERT_TRUE(gateway.Open(question, opened));
    ASSERT_TRUE(gateway.Remember());
    RadioKeys keys(gateway_flash, HostSha256);
    ASSERT_TRUE(keys.Load());
    GatewaySeal restarted(keys, cipher);
    EXPECT_FALSE(restarted.Open(question, opened));
    EXPECT_TRUE(restarted.Open(Sealed("two"), opened));
}

TEST_F(SealedMessage, CC05_WithoutAStoredSessionNothingIsSealed) {
    device_flash.CorruptNextWrite();
    Message sealed;
    EXPECT_FALSE(device.Seal(Text("one"), sealed));
    EXPECT_TRUE(device.Seal(Text("one"), sealed));
}

TEST_F(SealedMessage, CC05_ANewKeyStartsANewSession) {
    Sealed("one");
    ASSERT_TRUE(device_keys.Change(TestKey(2), false));
    ASSERT_TRUE(gateway_keys.Change(TestKey(2), true));
    GatewaySeal paired(gateway_keys, cipher);
    EXPECT_TRUE(paired.Open(Sealed("two"), opened));
}

TEST_F(SealedMessage, RefusesWhatDoesNotFit) {
    Message sealed;
    Message plain;
    EXPECT_FALSE(device.Seal(plain, sealed)) << "empty";
    plain.size = kMaxMessageSize - kSealedSize + 1;
    EXPECT_FALSE(device.Seal(plain, sealed));
    --plain.size;
    EXPECT_TRUE(device.Seal(plain, sealed));
    EXPECT_TRUE(gateway.Open(sealed, opened));
}

}  // namespace
