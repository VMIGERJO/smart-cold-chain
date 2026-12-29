// The gateway side of the demo: the real receiver, on a simulated radio. What it saves goes to the
// page.
#include <algorithm>
#include <array>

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
FROM_BOARD(aes_gcm)
bool aes_gcm(int open, const std::uint8_t* key, const std::uint8_t* nonce, const std::uint8_t* extra,
             std::uint32_t extra_size, const std::uint8_t* in, std::uint32_t size,
             std::uint8_t* out);
FROM_BOARD(on_record)
void on_record(std::uint32_t sequence, std::uint32_t seconds, std::int32_t load,
               std::uint32_t load_status, std::uint32_t load_calibration, std::int32_t air,
               std::uint32_t air_status, std::uint32_t alarm, std::uint32_t lid,
               std::uint32_t battery);
// The page keeps the original bytes for the report. `next` and `last_hash` already hold the
// position of an empty trip, and change if the page has records of this one.
FROM_BOARD(open_trip)
bool open_trip(const std::uint8_t* trip, const std::uint8_t* hash, std::uint32_t* next,
               std::uint8_t* last_hash);
FROM_BOARD(save_record) bool save_record(const std::uint8_t* record, const std::uint8_t* previous);
}

namespace {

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
                  static_cast<std::uint32_t>(reading.alarm), static_cast<std::uint32_t>(reading.lid),
                  reading.battery * kBatteryStepMillivolts);
        return true;
    }
};

// The gateway of the demo never loses its power, so its flash for the key can be plain memory.
class KeyMemory : public FlashDevice {
public:
    KeyMemory() { bytes_.fill(0xFF); }
    std::size_t Size() const override { return bytes_.size(); }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override {
        std::copy_n(bytes_.begin() + offset, size, data);
        return true;
    }
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override {
        std::copy_n(data, size, bytes_.begin() + offset);
        return true;
    }
    bool EraseSector(std::size_t offset) override {
        std::fill_n(bytes_.begin() + offset, kSectorSize, std::uint8_t{0xFF});
        return true;
    }

private:
    std::array<std::uint8_t, 2 * kSectorSize> bytes_;
};

bool PageSha256(const std::uint8_t* data, std::size_t size, Digest& out) {
    return sha256(data, size, out.data());
}

// So does the encryption.
constexpr Aes256Gcm kPageCipher{
    [](const RadioKey& key, const Nonce& nonce, const std::uint8_t* extra, std::size_t extra_size,
       const std::uint8_t* in, std::size_t size, std::uint8_t* out) {
        return aes_gcm(0, key.data(), nonce.data(), extra, extra_size, in, size, out);
    },
    [](const RadioKey& key, const Nonce& nonce, const std::uint8_t* extra, std::size_t extra_size,
       const std::uint8_t* in, std::size_t size, std::uint8_t* out) {
        return aes_gcm(1, key.data(), nonce.data(), extra, extra_size, in, size, out);
    }};

BoardRadio radio;
PageRecords records;
KeyMemory memory;
RadioKeys keys(memory, PageSha256);
RadioKey new_key{};
RecordReceiver receiver(radio, keys, kPageCipher, radio, records, PageSha256, LoraSettings{});

}  // namespace

extern "C" {

// The page writes a key here, and calls pair once, before the first message.
TO_PAGE(key_address) std::uint8_t* key_address() { return new_key.data(); }
TO_PAGE(pair) bool pair() { return keys.Load() && keys.Change(new_key, true); }

TO_PAGE(listen) int listen() { return receiver.Listen(0); }

}  // extern "C"
