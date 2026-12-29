#include "cold_chain/radio_keys.hpp"

#include <algorithm>

#include "byte_order.hpp"

namespace cold_chain {
namespace {

// Byte layout. The last bytes are the first half of the SHA-256 of everything before them.
constexpr std::uint8_t kMarker = 0x4B;
constexpr std::uint8_t kVersion = 1;
constexpr std::size_t kOrderOffset = 4;  // goes up with every slot
constexpr std::size_t kSessionOffset = 8;
constexpr std::size_t kCounterOffset = 12;
constexpr std::size_t kKeyOffset = 16;
constexpr std::size_t kCheckOffset = 48;
constexpr std::size_t kCheckSize = 16;

template <typename Bytes>
bool AreAll(const Bytes& bytes, std::uint8_t value) {
    return std::all_of(bytes.begin(), bytes.end(), [value](std::uint8_t b) { return b == value; });
}

}  // namespace

bool RadioKeys::Load() {
    has_key_ = false;
    number_ = {};
    order_ = 0;
    damaged_ = 0;
    slot_ = 0;
    std::array<std::size_t, 2> used{};
    for (std::size_t slot = 0; slot < 2 * kSlotsPerSector; ++slot) {
        Slot bytes{};
        if (!flash_.Read(slot * kSlotSize, bytes.data(), bytes.size())) {
            has_key_ = false;
            return false;
        }
        if (AreAll(bytes, 0xFF)) {
            continue;
        }
        used[slot / kSlotsPerSector] = slot % kSlotsPerSector + 1;
        if (AreAll(bytes, 0)) {
            continue;  // wiped
        }
        Digest hash{};
        if (!sha256_(bytes.data(), kCheckOffset, hash)) {
            has_key_ = false;
            return false;
        }
        if (!std::equal(hash.begin(), hash.begin() + kCheckSize, bytes.begin() + kCheckOffset) ||
            bytes[0] != kMarker || bytes[1] != kVersion) {
            ++damaged_;
            continue;
        }
        const auto order = GetNumber<std::uint32_t>(bytes, kOrderOffset);
        if (order < order_) {
            continue;
        }
        order_ = order;
        slot_ = slot;
        number_ = {GetNumber<std::uint32_t>(bytes, kSessionOffset),
                   GetNumber<std::uint32_t>(bytes, kCounterOffset)};
        std::copy_n(bytes.begin() + kKeyOffset, key_.size(), key_.begin());
        has_key_ = true;
    }
    const std::size_t sector = slot_ / kSlotsPerSector;
    next_ = sector * kSlotsPerSector + used[sector];
    return true;
}

bool RadioKeys::Write(const RadioKey& key, const MessageNumber& number) {
    const std::size_t sector = slot_ / kSlotsPerSector;
    std::size_t slot = next_;
    if (slot == (sector + 1) * kSlotsPerSector) {
        slot = (1 - sector) * kSlotsPerSector;
        if (!flash_.EraseSector(slot * kSlotSize)) {
            return false;
        }
    }
    Slot bytes{};
    bytes[0] = kMarker;
    bytes[1] = kVersion;
    PutNumber(bytes, kOrderOffset, order_ + 1);
    PutNumber(bytes, kSessionOffset, number.session);
    PutNumber(bytes, kCounterOffset, number.counter);
    std::copy(key.begin(), key.end(), bytes.begin() + kKeyOffset);
    Digest hash{};
    if (!sha256_(bytes.data(), kCheckOffset, hash)) {
        return false;
    }
    std::copy_n(hash.begin(), kCheckSize, bytes.begin() + kCheckOffset);

    Slot stored{};
    if (!flash_.Write(slot * kSlotSize, bytes.data(), bytes.size()) ||
        !flash_.Read(slot * kSlotSize, stored.data(), stored.size()) || stored != bytes) {
        Load();  // finds the end again, past the slot that failed
        return false;
    }
    ++order_;
    slot_ = slot;
    next_ = slot + 1;
    key_ = key;
    number_ = number;
    has_key_ = true;
    return true;
}

bool RadioKeys::NextSession(std::uint32_t& session) {
    // A damaged slot may have held a session that was used, and each slot raised it by one.
    const std::uint64_t next = std::uint64_t{number_.session} + damaged_ + 1;
    if (!has_key_ || next > UINT32_MAX) {
        return false;
    }
    const MessageNumber number{static_cast<std::uint32_t>(next), 0};
    if (!Write(key_, number)) {
        return false;
    }
    damaged_ = 0;
    session = number.session;
    return true;
}

bool RadioKeys::Store(const MessageNumber& number) { return has_key_ && Write(key_, number); }

bool RadioKeys::Change(const RadioKey& key, bool start_again) {
    if (has_key_ && key == key_) {
        return true;
    }
    MessageNumber number;
    if (!start_again) {
        number.session = number_.session + damaged_;
    }
    if (!Write(key, number)) {
        return false;
    }
    damaged_ = 0;
    return WipeOthers();
}

bool RadioKeys::WipeOthers() {
    // Flash can always turn ones into zeros, so this needs no erase.
    constexpr Slot kZeros{};
    for (std::size_t slot = 0; slot < 2 * kSlotsPerSector; ++slot) {
        Slot bytes{};
        if (!flash_.Read(slot * kSlotSize, bytes.data(), bytes.size())) {
            return false;
        }
        if (slot != slot_ && !AreAll(bytes, 0xFF) &&
            !flash_.Write(slot * kSlotSize, kZeros.data(), kZeros.size())) {
            return false;
        }
    }
    return true;
}

}  // namespace cold_chain
