// The gateway side of the demo: the real receiver, on a simulated radio. What it saves goes to the
// page.
#include "cold_chain/record_receiver.hpp"

using namespace cold_chain;

#define FROM_BOARD(name) __attribute__((import_module("board"), import_name(#name)))
#define TO_PAGE(name) __attribute__((export_name(#name), used))

extern "C" {
FROM_BOARD(now_micros) double now_micros();
FROM_BOARD(radio_send) bool radio_send(const std::uint8_t* data, std::uint32_t size);
// Returns the size of the message, or 0 if none arrived in time.
FROM_BOARD(radio_receive) std::uint32_t radio_receive(std::uint8_t* data, std::uint32_t timeout_ms);
FROM_BOARD(sha256) bool sha256(const std::uint8_t* data, std::uint32_t size, std::uint8_t* out);
FROM_BOARD(on_record)
void on_record(std::uint32_t sequence, std::uint32_t seconds, std::int32_t load,
               std::uint32_t load_status, std::uint32_t load_calibration, std::int32_t air,
               std::uint32_t air_status, std::uint32_t alarm);
// The page keeps the original bytes for the report. `next` and `last_hash` already hold the
// position of an empty trip, and change if the page has records of this one.
FROM_BOARD(open_trip)
bool open_trip(const std::uint8_t* trip, const std::uint8_t* hash, std::uint32_t* next,
               std::uint8_t* last_hash);
FROM_BOARD(save_record) bool save_record(const std::uint8_t* record, const std::uint8_t* previous);
}

namespace {

constexpr std::uint64_t kDeviceId = 0xDE300000000001;

class BoardRadio : public Radio, public Clock {
public:
    bool Send(const Message& message) override {
        return radio_send(message.bytes.data(), message.size);
    }
    bool Receive(Message& message, std::uint32_t timeout_ms) override {
        message.size = radio_receive(message.bytes.data(), timeout_ms);
        return message.size > 0;
    }
    std::uint64_t NowMicros() override { return static_cast<std::uint64_t>(now_micros()); }
};

class PageRecords : public ReceivedRecords {
public:
    bool Open(const Trip& trip, const Digest& hash, ReceivedUpTo& position) override {
        const TripBytes bytes = EncodeTrip(trip);
        return open_trip(bytes.data(), hash.data(), &position.next_sequence,
                         position.last_hash.data());
    }
    bool Save(const RecordBytes& bytes, const Digest& previous) override {
        Record record;
        if (!DecodeRecord(bytes, record) || !save_record(bytes.data(), previous.data())) {
            return false;
        }
        const Reading& reading = record.reading;
        on_record(record.sequence, reading.unix_seconds, reading.load.centi_celsius,
                  static_cast<std::uint32_t>(reading.load.status), reading.load.calibration,
                  reading.air.centi_celsius, static_cast<std::uint32_t>(reading.air.status),
                  static_cast<std::uint32_t>(reading.alarm));
        return true;
    }
};

bool PageSha256(const std::uint8_t* data, std::size_t size, Digest& out) {
    return sha256(data, size, out.data());
}

BoardRadio radio;
PageRecords records;
RecordReceiver receiver(radio, radio, records, PageSha256, LoraSettings{}, kDeviceId);

}  // namespace

extern "C" {

TO_PAGE(listen) int listen() { return receiver.Listen(0); }

}  // extern "C"
