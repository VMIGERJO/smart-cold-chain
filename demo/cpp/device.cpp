// The device side of the demo: the real probe driver and record log, on simulated hardware.
//
// The page starts one WebAssembly instance for each time the power comes on, and throws it away
// when the power fails. Everything in memory is then gone, as on a real board; only the flash,
// which lives outside this module, is left.
#include "cold_chain/ds18b20.hpp"
#include "cold_chain/record_log.hpp"

using namespace cold_chain;

#define FROM_BOARD(name) __attribute__((import_module("board"), import_name(#name)))
#define TO_PAGE(name) __attribute__((export_name(#name), used))

extern "C" {
FROM_BOARD(flash_size) std::uint32_t flash_size();
FROM_BOARD(flash_read) bool flash_read(std::uint32_t offset, std::uint8_t* data, std::uint32_t size);
FROM_BOARD(flash_write)
bool flash_write(std::uint32_t offset, const std::uint8_t* data, std::uint32_t size);
FROM_BOARD(flash_erase) bool flash_erase(std::uint32_t offset);
FROM_BOARD(bus_reset) bool bus_reset();
FROM_BOARD(bus_write) void bus_write(std::uint32_t byte);
FROM_BOARD(bus_read) std::uint32_t bus_read();
FROM_BOARD(wait_ms) void wait_ms(std::uint32_t milliseconds);
FROM_BOARD(sha256) bool sha256(const std::uint8_t* data, std::uint32_t size, std::uint8_t* out);
FROM_BOARD(on_measured)
void on_measured(std::uint32_t seconds, std::int32_t load, std::uint32_t load_status,
                 std::int32_t air, std::uint32_t air_status);
FROM_BOARD(on_record)
void on_record(std::uint32_t sequence, std::uint32_t seconds, std::int32_t load,
               std::uint32_t load_status, std::int32_t air, std::uint32_t air_status);
}

namespace {

// Invented numbers. 0x28 is the family code of the DS18B20.
constexpr ProbeId kLoadProbe{0x28, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0xD0};
constexpr ProbeId kAirProbe{0x28, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0xD1};
constexpr std::uint64_t kDeviceId = 0xDE300000000001;

class BoardFlash : public FlashDevice {
public:
    std::size_t Size() const override { return flash_size(); }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override {
        return flash_read(offset, data, size);
    }
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override {
        return flash_write(offset, data, size);
    }
    bool EraseSector(std::size_t offset) override { return flash_erase(offset); }
};

class BoardBus : public OneWireBus, public Delay {
public:
    bool Reset() override { return bus_reset(); }
    void WriteByte(std::uint8_t byte) override { bus_write(byte); }
    std::uint8_t ReadByte() override { return static_cast<std::uint8_t>(bus_read()); }
    void WaitMs(std::uint32_t milliseconds) override { wait_ms(milliseconds); }
};

class PageSink : public RecordSink {
public:
    void OnRecord(const Record& record) override {
        const Reading& reading = record.reading;
        on_record(record.sequence, reading.unix_seconds, reading.load.centi_celsius,
                  static_cast<std::uint32_t>(reading.load.status), reading.air.centi_celsius,
                  static_cast<std::uint32_t>(reading.air.status));
    }
};

// The hash comes from a library on the page: this code never contains its own.
bool PageSha256(const std::uint8_t* data, std::size_t size, Digest& out) {
    return sha256(data, size, out.data());
}

struct Device {
    BoardFlash flash;
    BoardBus bus;
    Ds18b20 load{bus, kLoadProbe};
    Ds18b20 air{bus, kAirProbe};
    RecordLog log{flash, PageSha256};
    Reading reading;
};

Device device;

}  // namespace

extern "C" {

TO_PAGE(boot) int boot() { return static_cast<int>(device.log.Mount()); }

TO_PAGE(measure) void measure(std::uint32_t seconds) {
    Reading& reading = device.reading;
    reading = Reading{};
    reading.unix_seconds = seconds;
    reading.clock_was_set = true;
    reading.device_id = kDeviceId;
    MeasureTemperatures(device.load, device.air, device.bus, reading);
    on_measured(seconds, reading.load.centi_celsius,
                static_cast<std::uint32_t>(reading.load.status), reading.air.centi_celsius,
                static_cast<std::uint32_t>(reading.air.status));
}

// Returns 0 only when the reading is safely in flash.
TO_PAGE(store) int store() { return static_cast<int>(device.log.Append(device.reading)); }

TO_PAGE(read_all) int read_all() {
    PageSink sink;
    return static_cast<int>(device.log.ForEach(sink));
}

TO_PAGE(record_count) std::uint32_t record_count() { return device.log.Summary().records; }
TO_PAGE(torn_count) std::uint32_t torn_count() { return device.log.Summary().torn_slots; }
TO_PAGE(damaged_count) std::uint32_t damaged_count() { return device.log.Summary().damaged_slots; }
TO_PAGE(capacity) std::uint32_t capacity() { return device.log.CapacitySlots(); }
TO_PAGE(free_slots) std::uint32_t free_slots() { return device.log.FreeSlots(); }

}  // extern "C"
