#include "cold_chain/lora_radio.hpp"

namespace cold_chain {

LoraRadio::LoraRadio(RadioLibHal& hal, const RadioPins& pins, const LoraSettings& settings,
                     AfterReceive after_receive)
    : module_(&hal, pins.select, pins.interrupt, pins.reset, pins.busy),
      chip_(&module_),
      settings_(settings),
      after_receive_(after_receive) {
    // The Wio-SX1262 feeds its precise clock from the radio chip, with this voltage.
    chip_.tcxoVoltage = Voltage1V8;
}

bool LoraRadio::Prepare() {
    if (!ready_) {
        ConfigLoRa_t config;
        config.frequency = kRadioHz;
        config.bandwidth = settings_.bandwidth_hz;
        config.spreadingFactor = settings_.spreading_factor;
        config.codingRate = settings_.coding_rate;
        config.preambleLength = settings_.preamble_symbols;
        config.power = kRadioPowerDbm;
        ready_ = chip_.begin(config) == RADIOLIB_ERR_NONE;
    }
    return ready_;
}

bool LoraRadio::Send(const Message& message) {
    if (!Prepare()) {
        return false;
    }
    ready_ = chip_.transmit(message.bytes.data(), message.size) == RADIOLIB_ERR_NONE;
    return ready_;
}

bool LoraRadio::Receive(Message& message, std::uint32_t timeout_ms) {
    if (!Prepare()) {
        return false;
    }
    const std::int16_t status = chip_.receive(message.bytes.data(), message.bytes.size(), timeout_ms);
    const bool received = status == RADIOLIB_ERR_NONE;
    if (received) {
        message.size = chip_.getPacketLength();
    }
    // Silence and a damaged message are normal. Anything else is a problem with the chip.
    ready_ = received || status == RADIOLIB_ERR_RX_TIMEOUT || status == RADIOLIB_ERR_CRC_MISMATCH;
    if (ready_ && after_receive_ == AfterReceive::kSleep) {
        ready_ = chip_.sleep() == RADIOLIB_ERR_NONE;
    }
    return received && message.size > 0;
}

}  // namespace cold_chain
