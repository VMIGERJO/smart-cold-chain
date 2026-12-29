#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/flash_device.hpp"
#include "cold_chain/record.hpp"

namespace cold_chain {

using RadioKey = std::array<std::uint8_t, 32>;

// Every message of the logger has a number that no other message under the same key ever gets. The
// session goes up at each start, and the counter at each message.
struct MessageNumber {
    std::uint32_t session = 0;
    std::uint32_t counter = 0;

    bool operator==(const MessageNumber& other) const {
        return session == other.session && counter == other.counter;
    }
    bool operator<(const MessageNumber& other) const {
        return session != other.session ? session < other.session : counter < other.counter;
    }
};

// Keeps the radio key in flash, together with a number that must survive a power cut: in the logger
// the session, and in the gateway the last question that it answered.
//
// The two share a slot, so nobody can lose the number and keep the key. Like the trips, the slots
// are in two sectors that take turns.
class RadioKeys {
public:
    // The flash must outlive this. It has two sectors.
    RadioKeys(FlashDevice& flash, Sha256 sha256) : flash_(flash), sha256_(sha256) {}

    // Call after every start. Returns false if the flash or the hash fails; there is no key then.
    bool Load();

    bool HasKey() const { return has_key_; }
    const RadioKey& Key() const { return key_; }

    // For the logger. Gives a session that was never used before, also after a power cut or damage
    // to the last slot. Without a stored session there may be no message, so false means: don't send.
    bool NextSession(std::uint32_t& session);

    // For the gateway. Store returns true once the number is safe in flash.
    const MessageNumber& Stored() const { return number_; }
    bool Store(const MessageNumber& number);

    // Changes the key and wipes the old one. The logger keeps counting its sessions; a gateway
    // passes `start_again`, because its new logger may have a lower session. Every key must be new:
    // an old one with a number that starts again would use numbers twice.
    bool Change(const RadioKey& key, bool start_again);

private:
    static constexpr std::size_t kSlotSize = 64;
    static constexpr std::size_t kSlotsPerSector = kSectorSize / kSlotSize;
    using Slot = std::array<std::uint8_t, kSlotSize>;

    bool Write(const RadioKey& key, const MessageNumber& number);
    bool WipeOthers();

    FlashDevice& flash_;
    Sha256 sha256_;
    bool has_key_ = false;
    RadioKey key_{};
    MessageNumber number_;
    std::uint32_t order_ = 0;    // of the newest slot
    std::uint32_t damaged_ = 0;  // slots that may have held a higher session
    std::size_t slot_ = 0;       // the newest
    std::size_t next_ = 0;       // the first free slot after it
};

}  // namespace cold_chain
