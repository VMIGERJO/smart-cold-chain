#pragma once

#include <cstdint>

#include "cold_chain/duty_cycle.hpp"
#include "cold_chain/lora.hpp"
#include "cold_chain/radio.hpp"
#include "cold_chain/radio_message.hpp"
#include "cold_chain/record.hpp"
#include "cold_chain/trip.hpp"

namespace cold_chain {

// How far the gateway is with one trip.
struct ReceivedUpTo {
    std::uint32_t next_sequence = 0;
    Digest last_hash{};  // that of the trip before the first record
};

// Where the gateway keeps the records of one device.
class ReceivedRecords {
public:
    ReceivedRecords() = default;
    virtual ~ReceivedRecords() = default;
    ReceivedRecords(const ReceivedRecords&) = delete;
    ReceivedRecords& operator=(const ReceivedRecords&) = delete;

    // The device is on this trip, and the next records belong to it. Changes `position` to that of
    // the last saved record, if the trip has any. Returns false if the trip cannot be stored.
    virtual bool Open(const Trip& trip, const Digest& hash, ReceivedUpTo& position) = 0;

    // Returns true only when the record is stored for good, because the device is then told that it
    // arrived. `bytes` is the same as in the device's memory. `previous` is the hash that it is
    // linked to; if that is not the last saved one, records are missing before it.
    virtual bool Save(const RecordBytes& bytes, const Digest& previous) = 0;

    // The time in seconds since 1970, or 0 if it is not known here.
    virtual std::uint32_t UnixSeconds() { return 0; }
};

// Waits for the question of a device, so that a gateway needs no setting to know which one it serves.
// Returns false if none came. The question gets no answer; the device asks again a minute later.
bool FindDevice(Radio& radio, Sha256 sha256, std::uint32_t timeout_ms, std::uint64_t& device_id);

// The gateway's side of the radio link, for one device (CC-05).
//
// It calculates the hash of every record again, and accepts only records that link up with the
// last one it has. It therefore ends with exactly the records in the device, in order.
class RecordReceiver {
public:
    // The references must outlive the receiver. After a restart it waits until the device tells
    // which trip it is on.
    RecordReceiver(Radio& radio, Clock& clock, ReceivedRecords& records, Sha256 sha256,
                   const LoraSettings& lora, std::uint64_t device_id)
        : radio_(radio),
          clock_(clock),
          records_(records),
          sha256_(sha256),
          lora_(lora),
          device_id_(device_id),
          duty_cycle_(kDutyCyclePermille, clock.NowMicros()) {}

    // Waits for one message, saves its records and answers. Returns false if nothing useful came.
    bool Listen(std::uint32_t timeout_ms);

private:
    // Returns false if the message should get no answer.
    bool Handle(const Message& message, Confirmation& answer);
    bool OpenTrip(const Question& question);
    bool SaveAll(const RecordsMessage& message);

    Radio& radio_;
    Clock& clock_;
    ReceivedRecords& records_;
    Sha256 sha256_;
    LoraSettings lora_;
    std::uint64_t device_id_;
    bool open_ = false;
    Digest trip_hash_{};
    ReceivedUpTo position_;
    DutyCycle duty_cycle_;
};

}  // namespace cold_chain
