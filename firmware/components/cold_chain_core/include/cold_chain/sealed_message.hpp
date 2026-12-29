#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/radio.hpp"
#include "cold_chain/radio_keys.hpp"

namespace cold_chain {

// AES-256 in Galois/Counter Mode. It hides the message, and adds a tag that only someone with the
// key can make. The platform supplies it from a known library, like the hash.
//
// Using a nonce twice with one key breaks it: both messages become readable, and others can then
// make tags. Everything in this file and in RadioKeys is there to prevent that.
using Nonce = std::array<std::uint8_t, 12>;
inline constexpr std::size_t kSealTagSize = 16;

struct Aes256Gcm {
    // `extra` is protected against changes, but not hidden. `out` gets size + kSealTagSize bytes and
    // may not overlap `in`. Returns false if the library fails.
    bool (*seal)(const RadioKey& key, const Nonce& nonce, const std::uint8_t* extra,
                 std::size_t extra_size, const std::uint8_t* in, std::size_t size,
                 std::uint8_t* out);
    // `size` includes the tag. Returns false if the message was not made with this key, nonce and
    // extra, and then `out` means nothing.
    bool (*open)(const RadioKey& key, const Nonce& nonce, const std::uint8_t* extra,
                 std::size_t extra_size, const std::uint8_t* in, std::size_t size,
                 std::uint8_t* out);
};

// What travels, with the first byte telling the version and the direction:
//
//   logger to gateway   kind, session (4), counter (4), the hidden message, tag (16)
//   gateway to logger   kind, the hidden message, tag (16)
//
// The answer has no number. It belongs to the message that it answers and uses the same one, with
// another first byte in the nonce. The logger therefore accepts only the answer to its last message.
inline constexpr std::size_t kSealedSize = 25;
inline constexpr std::size_t kSealedAnswerSize = 17;

// The logger's side.
class DeviceSeal {
public:
    // The keys must outlive this.
    DeviceSeal(RadioKeys& keys, const Aes256Gcm& cipher) : keys_(keys), cipher_(cipher) {}

    bool HasKey() const { return keys_.HasKey(); }

    // Gives every message a new number. The first one after a start or a new key takes a session
    // from flash. Returns false without a key, or if the flash or the library fails.
    bool Seal(const Message& plain, Message& out);

    // Returns false for everything except the answer to the last sealed message, once.
    bool Open(const Message& sealed, Message& out);

private:
    RadioKeys& keys_;
    Aes256Gcm cipher_;
    RadioKey session_key_{};  // that the session belongs to
    MessageNumber number_;
    bool has_session_ = false;
    bool waits_ = false;
};

// The gateway's side. It answers each message at most once, also after a restart.
class GatewaySeal {
public:
    // The keys must outlive this, and be loaded.
    GatewaySeal(RadioKeys& keys, const Aes256Gcm& cipher)
        : keys_(keys), cipher_(cipher), highest_(keys.Stored()) {}

    // Returns false for a message that was changed, that has another key, or whose number is not
    // higher than that of every message before it. An old message that someone sends again is
    // therefore refused.
    bool Open(const Message& sealed, Message& out);

    // Writes the number of the last opened message to flash. Call it before answering a question:
    // after a restart the gateway answers nothing else first, so no other number needs to be stored.
    bool Remember() { return keys_.Store(highest_); }

    // Seals the answer to the last opened message. The second time for one message returns false.
    bool Seal(const Message& plain, Message& out);

private:
    RadioKeys& keys_;
    Aes256Gcm cipher_;
    MessageNumber highest_;
    bool may_answer_ = false;
};

}  // namespace cold_chain
