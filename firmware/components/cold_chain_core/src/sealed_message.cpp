#include "cold_chain/sealed_message.hpp"

#include "byte_order.hpp"

namespace cold_chain {
namespace {

// The first byte: version 3 of the messages in the high half. Versions 1 and 2 were not encrypted.
constexpr std::uint8_t kFromDevice = 0x31;
constexpr std::uint8_t kFromGateway = 0x32;

constexpr std::size_t kSessionOffset = 1;
constexpr std::size_t kCounterOffset = 5;
constexpr std::size_t kHeadSize = 9;
constexpr std::size_t kAnswerHeadSize = 1;

static_assert(kHeadSize + kSealTagSize == kSealedSize);
static_assert(kAnswerHeadSize + kSealTagSize == kSealedAnswerSize);

Nonce NonceOf(std::uint8_t direction, const MessageNumber& number) {
    Nonce nonce{};
    nonce[0] = direction;
    PutNumber(nonce, 4, number.session);
    PutNumber(nonce, 8, number.counter);
    return nonce;
}

}  // namespace

bool DeviceSeal::Seal(const Message& plain, Message& out) {
    waits_ = false;
    if (!keys_.HasKey() || plain.size == 0 || plain.size + kSealedSize > kMaxMessageSize) {
        return false;
    }
    if (has_session_ && session_key_ == keys_.Key() && number_.counter < UINT32_MAX) {
        ++number_.counter;
    } else {
        has_session_ = keys_.NextSession(number_.session);
        if (!has_session_) {
            return false;
        }
        number_.counter = 0;
        session_key_ = keys_.Key();
    }
    out.bytes[0] = kFromDevice;
    PutNumber(out.bytes, kSessionOffset, number_.session);
    PutNumber(out.bytes, kCounterOffset, number_.counter);
    out.size = plain.size + kSealedSize;
    waits_ = cipher_.seal(session_key_, NonceOf(kFromDevice, number_), out.bytes.data(), kHeadSize,
                          plain.bytes.data(), plain.size, out.bytes.data() + kHeadSize);
    return waits_;
}

bool DeviceSeal::Open(const Message& sealed, Message& out) {
    if (!waits_ || sealed.size <= kSealedAnswerSize || sealed.size > sealed.bytes.size() ||
        sealed.bytes[0] != kFromGateway) {
        return false;
    }
    if (!cipher_.open(session_key_, NonceOf(kFromGateway, number_), sealed.bytes.data(),
                      kAnswerHeadSize, sealed.bytes.data() + kAnswerHeadSize,
                      sealed.size - kAnswerHeadSize, out.bytes.data())) {
        return false;
    }
    out.size = sealed.size - kSealedAnswerSize;
    waits_ = false;
    return true;
}

bool GatewaySeal::Open(const Message& sealed, Message& out) {
    may_answer_ = false;
    if (!keys_.HasKey() || sealed.size <= kSealedSize || sealed.size > sealed.bytes.size() ||
        sealed.bytes[0] != kFromDevice) {
        return false;
    }
    const MessageNumber number{GetNumber<std::uint32_t>(sealed.bytes, kSessionOffset),
                               GetNumber<std::uint32_t>(sealed.bytes, kCounterOffset)};
    if (!(highest_ < number) ||
        !cipher_.open(keys_.Key(), NonceOf(kFromDevice, number), sealed.bytes.data(), kHeadSize,
                      sealed.bytes.data() + kHeadSize, sealed.size - kHeadSize,
                      out.bytes.data())) {
        return false;
    }
    out.size = sealed.size - kSealedSize;
    highest_ = number;
    may_answer_ = true;
    return true;
}

bool GatewaySeal::Seal(const Message& plain, Message& out) {
    if (!may_answer_ || plain.size == 0 || plain.size + kSealedAnswerSize > kMaxMessageSize) {
        return false;
    }
    may_answer_ = false;
    out.bytes[0] = kFromGateway;
    out.size = plain.size + kSealedAnswerSize;
    return cipher_.seal(keys_.Key(), NonceOf(kFromGateway, highest_), out.bytes.data(),
                        kAnswerHeadSize, plain.bytes.data(), plain.size,
                        out.bytes.data() + kAnswerHeadSize);
}

}  // namespace cold_chain
