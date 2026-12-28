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
               std::uint32_t air_status);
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
    bool Save(const Record& record, const RecordBytes&) override {
        const Reading& reading = record.reading;
        on_record(record.sequence, reading.unix_seconds, reading.load.centi_celsius,
                  static_cast<std::uint32_t>(reading.load.status), reading.load.calibration,
                  reading.air.centi_celsius, static_cast<std::uint32_t>(reading.air.status));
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
