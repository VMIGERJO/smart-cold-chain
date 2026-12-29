#include "simulated_sx1262.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

using cold_chain::LoraSettings;
using cold_chain::Message;

namespace {

// Interrupt flags from the datasheet.
constexpr std::uint16_t kSent = 0x0001;
constexpr std::uint16_t kReceived = 0x0002;
constexpr std::uint16_t kHeaderOk = 0x0010;
constexpr std::uint16_t kChecksumWrong = 0x0040;
constexpr std::uint16_t kTimeout = 0x0200;

// "Standby, and nothing went wrong".
constexpr std::uint8_t kStatus = 0x22;
constexpr unsigned kVersionRegister = 0x0320;

template <std::size_t Size>
void Keep(const std::vector<std::uint8_t>& command, std::array<std::uint8_t, Size>& out) {
    if (command.size() < 1 + Size) {
        throw std::logic_error("a radio command is too short");
    }
    std::copy_n(command.begin() + 1, Size, out.begin());
}

}  // namespace

void SimulatedSx1262::Restart() {
    registers_.clear();
    // The real SX1262 calls itself that too.
    const std::string version = "SX1261 V2D 2D02";
    for (std::size_t i = 0; i < version.size(); ++i) {
        registers_[kVersionRegister + static_cast<unsigned>(i)] =
            static_cast<std::uint8_t>(version[i]);
    }
    buffer_.fill(0);
    frequency_.fill(0);
    modulation_.fill(0);
    packet_.fill(0);
    pa_.fill(0);
    tx_.fill(0);
    packet_type_ = 0;
    tcxo_ = 0xFF;
    antenna_switch_ = false;
    asleep_ = false;
    mask_ = 0;
    flags_ = 0;
    next_flags_ = 0;
}

std::uint32_t SimulatedSx1262::FrequencyHz() const {
    std::uint64_t steps = 0;
    for (const std::uint8_t byte : frequency_) {
        steps = steps << 8U | byte;
    }
    return static_cast<std::uint32_t>((steps * 32'000'000 + (1U << 24U)) >> 25U);
}

LoraSettings SimulatedSx1262::Settings() const {
    LoraSettings settings;
    settings.spreading_factor = modulation_[0];
    settings.bandwidth_hz = modulation_[1] == 0x04 ? 125'000 : 0;
    settings.coding_rate = static_cast<std::uint8_t>(modulation_[2] + 4);
    settings.preamble_symbols = static_cast<std::uint16_t>(packet_[0] << 8U | packet_[1]);
    return settings;
}

void SimulatedSx1262::digitalWrite(std::uint32_t pin, std::uint32_t value) {
    if (pin == kPins.select) {
        selected_ = value == 0;
        asleep_ = asleep_ && !selected_;  // a falling edge wakes the chip
    } else if (pin == kPins.reset && value == 0) {
        Restart();
        ++starts_;
    }
}

std::uint32_t SimulatedSx1262::digitalRead(std::uint32_t pin) {
    if (pin == kPins.interrupt) {
        return (Flags() & mask_) != 0 ? 1 : 0;
    }
    return pin == kPins.busy && asleep_ ? 1 : 0;
}

std::uint16_t SimulatedSx1262::Flags() {
    if (next_flags_ != 0 && Now() >= next_flags_at_) {
        flags_ = static_cast<std::uint16_t>(flags_ | next_flags_);
        next_flags_ = 0;
    }
    return flags_;
}

void SimulatedSx1262::RaiseLater(std::uint16_t flags, std::uint64_t micros) {
    next_flags_ = flags;
    next_flags_at_ = Now() + micros;
}

std::int16_t SimulatedSx1262::spiTransfer(std::uint8_t* out, std::size_t size, std::uint8_t* in) {
    if (!connected_) {
        std::fill_n(in, size, std::uint8_t{0});
        return RADIOLIB_ERR_NONE;
    }
    if (!selected_) {
        throw std::logic_error("the radio is not selected");
    }
    const Bytes command(out, out + size);
    const Bytes answer = Execute(command);
    std::fill_n(in, size, kStatus);
    if (answer.size() > size) {
        throw std::logic_error("the answer of the radio is not read completely");
    }
    std::copy(answer.begin(), answer.end(), in + (size - answer.size()));
    return RADIOLIB_ERR_NONE;
}

SimulatedSx1262::Bytes SimulatedSx1262::Execute(const Bytes& command) {
    const auto pair = [](std::uint16_t value) {
        return Bytes{static_cast<std::uint8_t>(value >> 8U), static_cast<std::uint8_t>(value & 0xFFU)};
    };
    switch (command.at(0)) {
        case 0x80:  // standby
            next_flags_ = 0;
            return {};
        case 0x84:  // sleep, and keep the settings
            if (command.at(1) != 0x04) {
                throw std::logic_error("this sleep forgets the settings");
            }
            asleep_ = true;
            return {};
        case 0x97:
            tcxo_ = command.at(1);
            return {};
        case 0x9D:
            antenna_switch_ = command.at(1) == 1;
            return {};
        case 0x8A:
            packet_type_ = command.at(1);
            return {};
        case 0x11:
            return {packet_type_};
        case 0x86:
            Keep(command, frequency_);
            return {};
        case 0x8B:
            Keep(command, modulation_);
            return {};
        case 0x8C:
            Keep(command, packet_);
            return {};
        case 0x95:
            Keep(command, pa_);
            return {};
        case 0x8E:
            Keep(command, tx_);
            return {};
        case 0x0D:  // write registers
            for (std::size_t i = 3; i < command.size(); ++i) {
                registers_[(static_cast<unsigned>(command[1]) << 8U | command[2]) +
                           static_cast<unsigned>(i - 3)] = command[i];
            }
            return {};
        case 0x1D: {  // read registers
            Bytes values;
            for (std::size_t i = 4; i < command.size(); ++i) {
                values.push_back(registers_[(static_cast<unsigned>(command[1]) << 8U | command[2]) +
                                            static_cast<unsigned>(i - 4)]);
            }
            return values;
        }
        case 0x0E:  // write the message
            for (std::size_t i = 2; i < command.size(); ++i) {
                buffer_.at(command[1] + i - 2) = command[i];
            }
            return {};
        case 0x1E: {  // read the message
            Bytes values;
            for (std::size_t i = 3; i < command.size(); ++i) {
                values.push_back(buffer_.at(command[1] + i - 3));
            }
            return values;
        }
        case 0x08:
            mask_ = static_cast<std::uint16_t>(command.at(3) << 8U | command.at(4));
            return {};
        case 0x12:
            return pair(Flags());
        case 0x02:
            flags_ = static_cast<std::uint16_t>(flags_ & ~(command.at(1) << 8U | command.at(2)));
            return {};
        case 0x13:
            return {received_size_, 0};
        case 0x83:
            Transmit();
            return {};
        case 0x82:
            Listen(static_cast<std::uint32_t>(command.at(1)) << 16U |
                   static_cast<std::uint32_t>(command.at(2)) << 8U | command.at(3));
            return {};
        case 0x17:  // errors: none
            return pair(0);
        case 0x00:  // nothing, sent to wake the chip
        case 0xC0:  // status
        case 0x07:  // clear errors
        case 0x89:  // calibrate
        case 0x98:
        case 0x96:  // power supply inside the chip
        case 0x93:  // what to do after a message
        case 0x8F:  // where messages start in the buffer
        case 0x9F:
        case 0xA0:
        case 0x88:
        case 0x14:
            return {};
        default:
            throw std::logic_error("unknown radio command " + std::to_string(command[0]));
    }
}

void SimulatedSx1262::Transmit() {
    Message message;
    message.size = packet_[3];
    std::copy_n(buffer_.begin(), message.size, message.bytes.begin());
    const std::uint32_t airtime = AirtimeMicros(Settings(), message.size);
    RaiseLater(kSent, airtime);
    if (on_send) {
        on_send(message, airtime);
    }
}

void SimulatedSx1262::Listen(std::uint32_t timeout) {
    const std::uint64_t micros = std::uint64_t{timeout} * 125 / 8;
    Message message;
    if (!on_listen || !on_listen(message, static_cast<std::uint32_t>(micros / 1000))) {
        RaiseLater(kTimeout, micros);
        return;
    }
    std::copy_n(message.bytes.begin(), message.size, buffer_.begin());
    received_size_ = static_cast<std::uint8_t>(message.size);
    RaiseLater(static_cast<std::uint16_t>(kReceived | kHeaderOk |
                                          (damage_next_ ? kChecksumWrong : 0)),
               std::min<std::uint64_t>(AirtimeMicros(Settings(), message.size), micros));
    damage_next_ = false;
}
