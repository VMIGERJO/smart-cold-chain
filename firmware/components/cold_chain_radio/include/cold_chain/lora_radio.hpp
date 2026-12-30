#pragma once

#include <RadioLib.h>

#include "cold_chain/kit.hpp"
#include "device_kit/lora.hpp"
#include "device_kit/radio.hpp"

namespace cold_chain {

inline constexpr std::uint32_t kRadioHz = 868'300'000;  // the middle of 868.0 to 868.6 MHz

// CC-09 allows 25 mW e.r.p., which is 13.98 dBm. The antenna is sold as 2 dBi. Radiated power is
// compared with a dipole, which has 2.15 dBi itself, so 13 dBm from the chip gives 12.85 dBm e.r.p.
// That leaves about 1 dB for a chip that sends more than it should.
inline constexpr std::int8_t kRadioPowerDbm = 13;

struct RadioPins {
    std::uint32_t select;
    std::uint32_t interrupt;
    std::uint32_t reset;
    std::uint32_t busy;
};

// How the Wio-SX1262 is connected to the XIAO ESP32S3. From the maker's documentation, and not yet
// checked on a board.
inline constexpr RadioPins kBoardRadioPins{41, 39, 42, 40};

// The SX1262 LoRa radio, driven by RadioLib. RadioLib reaches the pins through its own interface,
// so the chip and the test simulator each supply one.
class LoraRadio : public Radio {
public:
    enum class AfterReceive {
        kSleep,      // the device: saves the battery until the next message
        kStayAwake,  // the gateway: listens again at once
    };

    // `hal` must outlive the radio.
    LoraRadio(RadioLibHal& hal, const RadioPins& pins, const LoraSettings& settings,
              AfterReceive after_receive);

    // Both set up the chip first if that has not worked yet. After a failure they do that again, so
    // a radio that lost its settings comes back by itself.
    bool Send(const Message& message) override;
    bool Receive(Message& message, std::uint32_t timeout_ms) override;

private:
    bool Prepare();

    Module module_;
    SX1262 chip_;
    LoraSettings settings_;
    AfterReceive after_receive_;
    bool ready_ = false;
};

}  // namespace cold_chain
