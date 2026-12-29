#pragma once

#include <cstdint>

#include "cold_chain/duty_cycle.hpp"
#include "cold_chain/lora.hpp"
#include "cold_chain/radio.hpp"
#include "cold_chain/radio_message.hpp"
#include "cold_chain/record_log.hpp"
#include "cold_chain/sealed_message.hpp"
#include "cold_chain/trip.hpp"

namespace cold_chain {

enum class SendStatus {
    kUpToDate,      // the gateway has every record
    kNoAnswer,      // out of reach, or the message or its answer was lost
    kNoAirtime,     // the rest must wait, to stay within the duty cycle
    kDisagrees,     // the gateway has other records than this log; nothing was sent
    kRadioError,
    kLogError,
    kNoKey,         // not paired with a gateway yet, so nothing may be sent
    kSealError,     // the number of the message could not be stored, or the encryption failed
};

// The device's side of the radio link: store and forward (CC-05).
//
// Records stay in the log, and the sender only remembers how far the gateway is. It asks for that
// after every start and after every lost message, so forgetting it does no harm.
class RecordSender {
public:
    // The references must outlive the sender.
    RecordSender(RecordLog& log, Radio& radio, DeviceSeal& seal, Clock& clock,
                 const LoraSettings& lora)
        : log_(log),
          radio_(radio),
          seal_(seal),
          clock_(clock),
          lora_(lora),
          duty_cycle_(kDutyCyclePermille, clock.NowMicros()) {}

    // The trip that the log is mounted for, and its hash. Call after every start and for every new
    // trip, before Run. The airtime that was used stays used.
    void SetTrip(const Trip& trip, const Digest& hash);

    // Sends what the gateway does not have yet, as far as the duty cycle allows. Call it after each
    // new record. A second call for the same record is safe.
    SendStatus Run();

    // The gateway has confirmed all records before this one. Zero after a start, until it answers.
    std::uint32_t ConfirmedUpTo() const { return confirmed_.next_sequence; }

    // The time that the gateway told since the last call, or 0.
    std::uint32_t TakeTime() {
        const std::uint32_t told = told_time_;
        told_time_ = 0;
        return told;
    }

    bool HasKey() const { return seal_.HasKey(); }

    // Whether the log can be erased without losing a record that nobody else has.
    bool AllConfirmed() const { return confirmed_.next_sequence == log_.NextSequence(); }

private:
    // Encrypts and sends one message, and handles the answer. Returns kUpToDate if an answer came.
    SendStatus Exchange(const Message& message);
    // Moves `confirmed_` to where the gateway says it is.
    SendStatus Follow(const Confirmation& confirmation);
    LogStatus Collect(RecordsMessage& out);

    RecordLog& log_;
    Radio& radio_;
    DeviceSeal& seal_;
    Clock& clock_;
    LoraSettings lora_;
    Trip trip_;
    HashTag trip_tag_{};
    DutyCycle duty_cycle_;
    LogCursor confirmed_;
    bool gateway_known_ = false;
    std::uint32_t told_time_ = 0;
};

}  // namespace cold_chain
