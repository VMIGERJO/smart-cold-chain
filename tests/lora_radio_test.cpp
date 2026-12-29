// Cold chain M7: the LoRa driver, through the real RadioLib, against a simulated SX1262.
#include "cold_chain/lora_radio.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "simulated_sx1262.hpp"

using namespace cold_chain;

namespace {

Message MakeMessage(std::size_t size) {
    Message message;
    message.size = size;
    for (std::size_t i = 0; i < size; ++i) {
        message.bytes[i] = static_cast<std::uint8_t>(i * 7 + 1);
    }
    return message;
}

class LoraRadioTest : public ::testing::Test {
protected:
    LoraRadioTest() {
        chip.on_send = [this](const Message& message, std::uint32_t micros) {
            sent.push_back(message);
            airtime = micros;
        };
        chip.on_listen = [this](Message& message, std::uint32_t) {
            message = answer;
            return answer.size > 0;
        };
    }

    SimulatedSx1262 chip;
    LoraRadio radio{chip, SimulatedSx1262::kPins, LoraSettings{}, LoraRadio::AfterReceive::kSleep};
    std::vector<Message> sent;
    std::uint32_t airtime = 0;
    Message answer;
};

TEST_F(LoraRadioTest, CC09_SendsInTheChosenBandWithTheChosenPower) {
    ASSERT_TRUE(radio.Send(MakeMessage(35)));
    EXPECT_NEAR(chip.FrequencyHz(), 868'300'000, 1);
    const LoraSettings settings = chip.Settings();
    EXPECT_EQ(settings.spreading_factor, LoraSettings{}.spreading_factor);
    EXPECT_EQ(settings.bandwidth_hz, LoraSettings{}.bandwidth_hz);
    EXPECT_EQ(settings.coding_rate, LoraSettings{}.coding_rate);
    EXPECT_EQ(settings.preamble_symbols, LoraSettings{}.preamble_symbols);
    // The row for 13 dBm in the measured table of RadioLib 8.0.0. Only a power meter can show what
    // really leaves the antenna.
    EXPECT_EQ(chip.PowerAmplifier(), (std::array<std::uint8_t, 2>{1, 4}));
    EXPECT_EQ(chip.PowerSetting(), 19);
    EXPECT_TRUE(chip.ChecksMessages());
}

TEST_F(LoraRadioTest, CC09_TheRadiatedPowerIsBelow25Milliwatt) {
    constexpr double kAntennaDbi = 2;
    constexpr double kDipoleDbi = 2.15;
    EXPECT_LT(std::pow(10, (kRadioPowerDbm + kAntennaDbi - kDipoleDbi) / 10), 25);
}

// The duty cycle counts with our own formula, so another one has to agree.
TEST_F(LoraRadioTest, CC09_RadioLibCalculatesTheSameAirtime) {
    Module module(&chip, 41, 39, 42, 40);
    SX1262 other(&module);
    ConfigLoRa_t config;
    config.codingRate = LoraSettings{}.coding_rate;
    ASSERT_EQ(other.begin(config), RADIOLIB_ERR_NONE);
    for (std::size_t size = 1; size <= kMaxMessageSize; ++size) {
        EXPECT_NEAR(AirtimeMicros(LoraSettings{}, size),
                    static_cast<double>(other.getTimeOnAir(size)), 1)
            << size;
    }
}

TEST_F(LoraRadioTest, UsesTheOscillatorAndAntennaSwitchOfTheBoard) {
    ASSERT_TRUE(radio.Send(MakeMessage(1)));
    EXPECT_EQ(chip.OscillatorVoltage(), 0x02);  // 1.8 V
    EXPECT_TRUE(chip.SwitchesAntenna());
}

TEST_F(LoraRadioTest, CC05_MessagesOfEveryLengthStayTheSame) {
    for (std::size_t size = 1; size <= kMaxMessageSize; ++size) {
        const Message message = MakeMessage(size);
        ASSERT_TRUE(radio.Send(message));
        EXPECT_EQ(sent.back().size, size);
        EXPECT_EQ(sent.back().bytes, message.bytes);
        answer = message;
        Message received;
        ASSERT_TRUE(radio.Receive(received, 1000)) << size;
        EXPECT_EQ(received.size, size);
        EXPECT_TRUE(std::equal(message.bytes.begin(), message.bytes.begin() + size,
                               received.bytes.begin()));
    }
    EXPECT_EQ(chip.Starts(), 1U);
}

TEST_F(LoraRadioTest, ReturnsAfterTheMessageIsOut) {
    ASSERT_TRUE(radio.Send(MakeMessage(1)));
    const auto before = chip.micros();
    ASSERT_TRUE(radio.Send(MakeMessage(161)));
    EXPECT_GE(chip.micros() - before, airtime);
    EXPECT_EQ(airtime, AirtimeMicros(LoraSettings{}, 161));
}

TEST_F(LoraRadioTest, SilenceAndDamageAreNoReasonToStartAgain) {
    Message received;
    ASSERT_TRUE(radio.Send(MakeMessage(35)));
    const auto before = chip.millis();
    EXPECT_FALSE(radio.Receive(received, 400));
    EXPECT_NEAR(static_cast<double>(chip.millis() - before), 400, 20);
    answer = MakeMessage(25);
    chip.DamageNextMessage();
    EXPECT_FALSE(radio.Receive(received, 400));
    EXPECT_TRUE(radio.Receive(received, 400));
    EXPECT_EQ(chip.Starts(), 1U);
}

TEST_F(LoraRadioTest, SleepsBetweenTwoMinutes) {
    Message received;
    ASSERT_TRUE(radio.Send(MakeMessage(35)));
    EXPECT_FALSE(chip.IsAsleep());
    radio.Receive(received, 400);
    EXPECT_TRUE(chip.IsAsleep());
    EXPECT_TRUE(radio.Send(MakeMessage(35)));

    LoraRadio gateway(chip, SimulatedSx1262::kPins, LoraSettings{},
                      LoraRadio::AfterReceive::kStayAwake);
    gateway.Receive(received, 400);
    EXPECT_FALSE(chip.IsAsleep());
}

TEST_F(LoraRadioTest, CC05_ComesBackAfterAFaultWithTheSameSettings) {
    chip.SetConnected(false);
    EXPECT_FALSE(radio.Send(MakeMessage(35)));
    Message received;
    EXPECT_FALSE(radio.Receive(received, 400));
    chip.SetConnected(true);
    EXPECT_TRUE(radio.Send(MakeMessage(35)));
    EXPECT_NEAR(chip.FrequencyHz(), 868'300'000, 1);
    ASSERT_EQ(sent.size(), 1U);
}

}  // namespace
