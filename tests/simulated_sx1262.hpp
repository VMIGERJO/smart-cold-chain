#pragma once

#include <RadioLib.h>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

#include "cold_chain/lora_radio.hpp"

// The SX1262 radio chip behind its pins and SPI bus: the commands that a LoRa link needs. It throws
// std::logic_error on a command it does not know, and on one that a real chip could not hear
// because it is asleep. It knows nothing of noise, range or real power.
class SimulatedSx1262 : public RadioLibHal {
public:
    static constexpr cold_chain::RadioPins kPins = cold_chain::kBoardRadioPins;

    SimulatedSx1262() : RadioLibHal(0, 1, 0, 1, 1, 2) { Restart(); }

    // Called when a message has left the antenna, with how long that took.
    std::function<void(const cold_chain::Message&, std::uint32_t airtime_micros)> on_send;
    // Called when the chip starts to listen. Returns whether a message comes in time.
    std::function<bool(cold_chain::Message&, std::uint32_t timeout_ms)> on_listen;

    // What the chip was told, read back from its registers.
    std::uint32_t FrequencyHz() const;
    cold_chain::LoraSettings Settings() const;
    std::array<std::uint8_t, 2> PowerAmplifier() const { return {pa_[0], pa_[1]}; }
    std::int8_t PowerSetting() const { return static_cast<std::int8_t>(tx_[0]); }
    std::uint8_t OscillatorVoltage() const { return tcxo_; }
    bool SwitchesAntenna() const { return antenna_switch_; }
    bool ChecksMessages() const { return packet_[4] != 0; }
    bool IsAsleep() const { return asleep_; }
    unsigned Starts() const { return starts_; }

    void SetConnected(bool connected) { connected_ = connected; }
    void DamageNextMessage() { damage_next_ = true; }
    // A dip in the supply: the chip forgets everything.
    void Restart();

    void pinMode(std::uint32_t, std::uint32_t) override {}
    void digitalWrite(std::uint32_t pin, std::uint32_t value) override;
    std::uint32_t digitalRead(std::uint32_t pin) override;
    void attachInterrupt(std::uint32_t, void (*)(), std::uint32_t) override {}
    void detachInterrupt(std::uint32_t) override {}
    void delay(RadioLibTime_t ms) override { Wait(std::uint64_t{ms} * 1000); }
    void delayMicroseconds(RadioLibTime_t us) override { Wait(us); }
    RadioLibTime_t millis() override { return static_cast<RadioLibTime_t>(Now() / 1000); }
    RadioLibTime_t micros() override { return static_cast<RadioLibTime_t>(Now()); }
    long pulseIn(std::uint32_t, std::uint32_t, RadioLibTime_t) override { return 0; }
    std::int16_t spiBegin() override { return RADIOLIB_ERR_NONE; }
    void spiBeginTransaction() override {}
    std::int16_t spiTransfer(std::uint8_t* out, std::size_t size, std::uint8_t* in) override;
    void spiEndTransaction() override {}
    std::int16_t spiEnd() override { return RADIOLIB_ERR_NONE; }
    void yield() override { Wait(500); }

protected:
    // The emulator replaces these two by the clock of the chip.
    virtual std::uint64_t Now() { return now_; }
    virtual void Wait(std::uint64_t micros) { now_ += micros; }

private:
    using Bytes = std::vector<std::uint8_t>;

    // Returns the answer, without the status byte.
    Bytes Execute(const Bytes& command);
    void Transmit();
    void Listen(std::uint32_t timeout);
    void RaiseLater(std::uint16_t flags, std::uint64_t micros);
    std::uint16_t Flags();

    std::uint64_t now_ = 0;
    bool connected_ = true;
    bool selected_ = false;
    bool asleep_ = false;
    bool damage_next_ = false;
    unsigned starts_ = 0;

    std::map<unsigned, std::uint8_t> registers_;
    std::array<std::uint8_t, 256> buffer_{};
    std::array<std::uint8_t, 4> frequency_{};
    std::array<std::uint8_t, 4> modulation_{};
    std::array<std::uint8_t, 6> packet_{};
    std::array<std::uint8_t, 4> pa_{};
    std::array<std::uint8_t, 2> tx_{};
    std::uint8_t packet_type_ = 0;
    std::uint8_t tcxo_ = 0xFF;
    bool antenna_switch_ = false;
    std::uint8_t received_size_ = 0;
    std::uint16_t mask_ = 0;
    std::uint16_t flags_ = 0;
    std::uint16_t next_flags_ = 0;
    std::uint64_t next_flags_at_ = 0;
};
