#include "simulated_probes.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

using cold_chain::ProbeId;

namespace {
constexpr std::uint16_t kPowerOnTemperature = 0x0550;  // 85 °C

unsigned ResolutionBits(std::uint8_t config) { return 9U + ((config >> 5U) & 3U); }

// Written apart from the code under test, so that one mistake cannot hide in both.
std::uint8_t ProbeCrc(const std::vector<std::uint8_t>& bytes) {
    unsigned crc = 0;
    for (const std::uint8_t byte : bytes) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            const unsigned feedback = (crc ^ (static_cast<unsigned>(byte) >> bit)) & 1U;
            crc >>= 1U;
            if (feedback != 0) {
                crc ^= 0x8CU;
            }
        }
    }
    return static_cast<std::uint8_t>(crc);
}
}  // namespace

void SimulatedProbes::Probe::PowerOn() {
    temperature = kPowerOnTemperature;
    high = 0x4B;
    low = 0x46;
    config = saved_config;
    measuring = false;
}

void SimulatedProbes::Add(const ProbeId& id, double celsius) {
    Probe probe;
    probe.id = id;
    probe.celsius = celsius;
    probe.PowerOn();
    probes_.push_back(probe);
    selected_ = nullptr;
}

SimulatedProbes::Probe& SimulatedProbes::Find(const ProbeId& id) {
    const auto found = std::find_if(probes_.begin(), probes_.end(),
                                    [&id](const Probe& probe) { return probe.id == id; });
    if (found == probes_.end()) {
        throw std::logic_error("no such probe");
    }
    return *found;
}

void SimulatedProbes::SetPlugged(const ProbeId& id, bool plugged) {
    Probe& probe = Find(id);
    if (plugged && !probe.plugged) {
        probe.PowerOn();
    }
    probe.plugged = plugged;
}

void SimulatedProbes::SetSavedResolution(const ProbeId& id, unsigned bits) {
    Probe& probe = Find(id);
    probe.saved_config = static_cast<std::uint8_t>(((bits - 9U) << 5U) | 0x1FU);
    probe.PowerOn();
}

void SimulatedProbes::PowerCycle() {
    for (Probe& probe : probes_) {
        probe.PowerOn();
    }
    phase_ = Phase::kIdle;
}

void SimulatedProbes::Finish(Probe& probe) const {
    if (probe.measuring && now_ms_ >= probe.ready_at_ms) {
        probe.temperature = probe.next_temperature;
        probe.measuring = false;
    }
}

void SimulatedProbes::StartMeasuring(Probe& probe) {
    if (probe.ignore_next_start) {
        probe.ignore_next_start = false;
        return;
    }
    const unsigned dropped_bits = 12U - ResolutionBits(probe.config);
    probe.celsius += probe.drift;
    const double shown = probe.celsius + probe.error.At(probe.celsius);
    const auto sixteenths = static_cast<std::int16_t>(std::lround(shown * 16));
    const unsigned mask = 0xFFFFU << dropped_bits;
    probe.next_temperature = static_cast<std::uint16_t>(static_cast<std::uint16_t>(sixteenths) & mask);
    probe.measuring = true;
    probe.ready_at_ms = now_ms_ + (cold_chain::kConversionMs >> dropped_bits);
}

void SimulatedProbes::PrepareResult() {
    const Probe& probe = *selected_;
    result_ = {static_cast<std::uint8_t>(probe.temperature & 0xFFU),
               static_cast<std::uint8_t>(probe.temperature >> 8U),
               probe.high,
               probe.low,
               probe.config,
               0xFF,
               0x0C,
               0x10};
    result_.push_back(ProbeCrc(result_));
    sent_ = 0;
    if (results_to_corrupt_ > 0) {
        --results_to_corrupt_;
        std::vector<unsigned> bits(result_.size() * 8);
        for (unsigned i = 0; i < bits.size(); ++i) {
            bits[i] = i;
        }
        std::shuffle(bits.begin(), bits.end(), random_);
        const std::size_t flips = 1 + random_() % 3;
        for (std::size_t i = 0; i < flips; ++i) {
            std::uint8_t& byte = result_[bits[i] / 8];
            byte = static_cast<std::uint8_t>(byte ^ (1U << (bits[i] % 8)));
        }
    }
}

bool SimulatedProbes::Reset() {
    phase_ = Phase::kIdle;
    selected_ = nullptr;
    if (shorted_) {
        return false;
    }
    if (std::none_of(probes_.begin(), probes_.end(), [](const Probe& p) { return p.plugged; })) {
        return false;
    }
    phase_ = Phase::kAddress;
    received_.clear();
    if (short_after_next_reset_) {
        short_after_next_reset_ = false;
        shorted_ = true;
    }
    return true;
}

void SimulatedProbes::WriteByte(std::uint8_t byte) {
    if (shorted_) {
        return;
    }
    switch (phase_) {
        case Phase::kAddress:
            if (received_.empty() && byte == 0x33) {
                SendNumbers();
                return;
            }
            received_.push_back(byte);
            if (received_[0] != 0x55) {
                throw std::logic_error("only Match ROM and Read ROM are simulated");
            }
            if (received_.size() == 1 + sizeof(ProbeId)) {
                for (Probe& probe : probes_) {
                    if (probe.plugged &&
                        std::equal(probe.id.begin(), probe.id.end(), received_.begin() + 1)) {
                        selected_ = &probe;
                    }
                }
                received_.clear();
                phase_ = Phase::kCommand;
            }
            return;
        case Phase::kCommand:
            if (byte == 0x4E) {
                phase_ = Phase::kWriteSettings;
            } else if (byte == 0x44) {
                phase_ = Phase::kStatus;
                if (selected_ != nullptr) {
                    StartMeasuring(*selected_);
                }
            } else if (byte == 0xBE) {
                phase_ = Phase::kSendResult;
                if (selected_ != nullptr) {
                    Finish(*selected_);
                    PrepareResult();
                }
            } else {
                throw std::logic_error("unknown probe command");
            }
            return;
        case Phase::kWriteSettings:
            received_.push_back(byte);
            if (received_.size() == 3) {
                if (selected_ != nullptr) {
                    selected_->high = received_[0];
                    selected_->low = received_[1];
                    selected_->config = static_cast<std::uint8_t>((received_[2] & 0x60U) | 0x1FU);
                }
                phase_ = Phase::kIdle;
            }
            return;
        case Phase::kIdle:
        case Phase::kStatus:
        case Phase::kSendResult:
            throw std::logic_error("write without a reset first");
    }
}

// Every probe on the wire sends its number at once. A bit reads as 0 if any of them pulls it low.
void SimulatedProbes::SendNumbers() {
    result_.assign(sizeof(ProbeId), 0xFF);
    for (Probe& probe : probes_) {
        if (probe.plugged) {
            selected_ = &probe;
            for (std::size_t i = 0; i < result_.size(); ++i) {
                result_[i] = static_cast<std::uint8_t>(result_[i] & probe.id[i]);
            }
        }
    }
    sent_ = 0;
    phase_ = Phase::kSendResult;
}

std::uint8_t SimulatedProbes::ReadByte() {
    if (shorted_) {
        return 0x00;
    }
    if (selected_ == nullptr || !selected_->plugged) {
        return 0xFF;
    }
    if (phase_ == Phase::kStatus) {
        Finish(*selected_);
        return selected_->measuring ? 0x00 : 0xFF;
    }
    if (phase_ == Phase::kSendResult && sent_ < result_.size()) {
        return result_[sent_++];
    }
    return 0xFF;
}
