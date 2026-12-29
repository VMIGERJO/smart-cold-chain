#include "simulated_wire.hpp"

#include <algorithm>
#include <stdexcept>

void SimulatedWire::BeginExact() {
    exact_ = true;
    exact_since_ = now_;
}

void SimulatedWire::EndExact() {
    exact_ = false;
    longest_exact_ = std::max(longest_exact_, static_cast<std::uint32_t>(now_ - exact_since_));
    now_ += interruption_;
}

void SimulatedWire::PullLow() {
    if (is_low_) {
        return;
    }
    if (now_ < slot_ends_) {
        throw std::logic_error("the next pulse starts before the last bit has ended");
    }
    is_low_ = true;
    low_since_ = now_;
    // A probe that has a 0 to send starts pulling at the falling edge.
    if (probes_.IsSending() && !probes_.IsShorted()) {
        ReadSlot();
    }
}

void SimulatedWire::Release() {
    if (!is_low_) {
        return;
    }
    is_low_ = false;
    if (!exact_) {
        now_ += interruption_;
    }
    const std::uint64_t low = now_ - low_since_;
    if (low >= 480) {
        AfterReset();
        return;
    }
    slot_ends_ = low_since_ + std::max<std::uint64_t>(60, low) + 1;
    if (low < 1 || (low > 15 && low < 60) || low > 120) {
        throw std::logic_error("a low pulse of a length that means nothing");
    }
    if (!probes_.IsSending()) {
        WriteSlot(low <= 15);
    } else if (low > 15) {
        throw std::logic_error("a 0 was written while a probe sends");
    }
}

bool SimulatedWire::IsHigh() {
    const bool probe_pulls = now_ >= probe_low_from_ && now_ < probe_low_until_;
    return !is_low_ && !probe_pulls && !probes_.IsShorted();
}

void SimulatedWire::AfterReset() {
    bits_ = 0;
    byte_ = 0;
    const bool present = probes_.Reset();
    probe_low_from_ = now_ + Between(15, 60);
    probe_low_until_ = present ? probe_low_from_ + Between(60, 240) : probe_low_from_;
    slot_ends_ = now_ + 480;
}

void SimulatedWire::ReadSlot() {
    if (bits_ == 0) {
        byte_ = probes_.ReadByte();
    }
    const bool bit = ((byte_ >> bits_) & 1U) != 0;
    bits_ = (bits_ + 1) % 8;
    // The value holds for 15 µs, and the wire is high again within 60.
    probe_low_from_ = now_;
    probe_low_until_ = bit ? now_ : now_ + Between(15, 60);
}

void SimulatedWire::WriteSlot(bool bit) {
    byte_ |= (bit ? 1U : 0U) << bits_;
    if (++bits_ == 8) {
        const auto byte = static_cast<std::uint8_t>(byte_);
        bits_ = 0;
        byte_ = 0;
        probes_.WriteByte(byte);
    }
}
