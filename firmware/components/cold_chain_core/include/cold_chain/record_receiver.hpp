#pragma once

#include <cstdint>

#include "cold_chain/duty_cycle.hpp"
#include "cold_chain/lora.hpp"
#include "cold_chain/radio.hpp"
#include "cold_chain/radio_message.hpp"
#include "cold_chain/record.hpp"

namespace cold_chain {

// Where the gateway keeps the records of one device.
class ReceivedRecords {
public:
    ReceivedRecords() = default;
    virtual ~ReceivedRecords() = default;
    ReceivedRecords(const ReceivedRecords&) = delete;
    ReceivedRecords& operator=(const ReceivedRecords&) = delete;

    // Returns true only when the record is stored for good, because the device is then told that it
    // arrived. `bytes` is the same as in the device's memory.
    virtual bool Save(const Record& record, const RecordBytes& bytes) = 0;
};

// How far the gateway is with one device.
struct ReceivedUpTo {
    std::uint32_t next_sequence = 0;
    Digest last_hash{};  // all zero before the first record
};

// The gateway's side of the radio link, for one device (CC-05).
//
// It calculates the hash of every record again, and accepts only records that link up with the
// last one it has. It therefore ends with exactly the records in the device, in order.
class RecordReceiver {
public:
    // After a restart, `position` is that of the last saved record. The references must outlive
    // the receiver.
    RecordReceiver(Radio& radio, Clock& clock, ReceivedRecords& records, Sha256 sha256,
                   const LoraSettings& lora, std::uint64_t device_id,
                   const ReceivedUpTo& position = {})
        : radio_(radio),
          clock_(clock),
          records_(records),
          sha256_(sha256),
          lora_(lora),
          device_id_(device_id),
          position_(position),
          duty_cycle_(kDutyCyclePermille, clock.NowMicros()) {}

    // Waits for one message, saves its records and answers. Returns false if nothing useful came.
    bool Listen(std::uint32_t timeout_ms);

    const ReceivedUpTo& Position() const { return position_; }

private:
    // Returns false if the message should get no answer.
    bool Handle(const Message& message);
    bool SaveAll(const RecordsMessage& message);

    Radio& radio_;
    Clock& clock_;
    ReceivedRecords& records_;
    Sha256 sha256_;
    LoraSettings lora_;
    std::uint64_t device_id_;
    ReceivedUpTo position_;
    DutyCycle duty_cycle_;
};

}  // namespace cold_chain
