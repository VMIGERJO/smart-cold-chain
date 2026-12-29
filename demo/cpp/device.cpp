// The device side of the demo: the real logger, on simulated hardware.
//
// The page starts one WebAssembly instance for each time the power comes on, and throws it away
// when the power fails. Everything in memory is then gone, as on a real board; only the flash,
// which lives outside this module, is left.
#include <optional>

#include "cold_chain/logger.hpp"
#include "cold_chain/model_predictor.hpp"
#include "cold_chain/screens.hpp"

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
FROM_BOARD(now_micros) double now_micros();
FROM_BOARD(radio_send) bool radio_send(const std::uint8_t* data, std::uint32_t size);
// Returns the size of the message, or 0 if none arrived in time.
FROM_BOARD(radio_receive) std::uint32_t radio_receive(std::uint8_t* data, std::uint32_t timeout_ms);
FROM_BOARD(sha256) bool sha256(const std::uint8_t* data, std::uint32_t size, std::uint8_t* out);
FROM_BOARD(aes_gcm)
bool aes_gcm(int open, const std::uint8_t* key, const std::uint8_t* nonce, const std::uint8_t* extra,
             std::uint32_t extra_size, const std::uint8_t* in, std::uint32_t size,
             std::uint8_t* out);
// The voltage of the battery pack.
FROM_BOARD(battery_millivolts) std::uint32_t battery_millivolts();
FROM_BOARD(on_measured)
void on_measured(std::uint32_t seconds, std::int32_t load, std::uint32_t load_status,
                 std::uint32_t load_calibration, std::int32_t air, std::uint32_t air_status,
                 std::uint32_t alarm, std::uint32_t lid, std::uint32_t battery);
FROM_BOARD(on_record)
void on_record(std::uint32_t sequence, std::uint32_t seconds, std::int32_t load,
               std::uint32_t load_status, std::uint32_t load_calibration, std::int32_t air,
               std::uint32_t air_status, std::uint32_t alarm, std::uint32_t lid,
               std::uint32_t battery);
FROM_BOARD(on_calibration_point)
void on_calibration_point(std::uint32_t number, std::int32_t measured, std::int32_t reference);
FROM_BOARD(on_trip)
void on_trip(std::uint32_t number, std::uint32_t seconds, std::uint32_t profile, std::int32_t low,
             std::int32_t high);
}

namespace {

// Invented numbers. 0x28 is the family code of the DS18B20.
constexpr ProbeId kLoadProbe{0x28, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x29};
constexpr ProbeId kAirProbe{0x28, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x70};
constexpr std::uint64_t kDeviceId = 0xDE300000000001;

// A part of the flash. The chip divides its flash in the same way, with a partition table.
class Partition : public FlashDevice {
public:
    Partition(std::size_t start, std::size_t size) : start_(start), size_(size) {}

    std::size_t Size() const override { return size_; }
    bool Read(std::size_t offset, std::uint8_t* data, std::size_t size) override {
        return Fits(offset, size) && flash_read(start_ + offset, data, size);
    }
    bool Write(std::size_t offset, const std::uint8_t* data, std::size_t size) override {
        return Fits(offset, size) && flash_write(start_ + offset, data, size);
    }
    bool EraseSector(std::size_t offset) override {
        return Fits(offset, kSectorSize) && flash_erase(start_ + offset);
    }

private:
    bool Fits(std::size_t offset, std::size_t size) const {
        return offset <= size_ && size <= size_ - offset;
    }

    std::size_t start_;
    std::size_t size_;
};

class BoardBus : public OneWireBus, public Delay {
public:
    bool Reset() override { return bus_reset(); }
    void WriteByte(std::uint8_t byte) override { bus_write(byte); }
    std::uint8_t ReadByte() override { return static_cast<std::uint8_t>(bus_read()); }
    void WaitMs(std::uint32_t milliseconds) override { wait_ms(milliseconds); }
};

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

class PageBattery : public BatteryGauge {
public:
    bool Read(std::uint32_t& millivolts) override {
        millivolts = battery_millivolts();
        return true;
    }
};

class PageSink : public RecordSink {
public:
    void OnRecord(const Record& record) override {
        const Reading& reading = record.reading;
        on_record(record.sequence, reading.unix_seconds, reading.load.centi_celsius,
                  static_cast<std::uint32_t>(reading.load.status), reading.load.calibration,
                  reading.air.centi_celsius, static_cast<std::uint32_t>(reading.air.status),
                  static_cast<std::uint32_t>(reading.alarm), static_cast<std::uint32_t>(reading.lid),
                  reading.battery * kBatteryStepMillivolts);
    }
};

// The hash comes from a library on the page: this code never contains its own.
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

struct Device {
    // The last sector holds the calibrations, the two before it the trips, and the two before those
    // the radio key.
    Partition records{0, flash_size() - 5 * kSectorSize};
    Partition key_slots{flash_size() - 5 * kSectorSize, 2 * kSectorSize};
    Partition trip_slots{flash_size() - 3 * kSectorSize, 2 * kSectorSize};
    Partition calibrations{flash_size() - kSectorSize, kSectorSize};
    BoardBus bus;
    Ds18b20 load{bus, kLoadProbe};
    Ds18b20 air{bus, kAirProbe};
    RecordLog log{records, PageSha256};
    BoardRadio radio;
    TripKeeper trips{trip_slots, log, PageSha256};
    RadioKeys keys{key_slots, PageSha256};
    DeviceSeal seal{keys, kPageCipher};
    RecordSender sender{log, radio, seal, radio, LoraSettings{}};
    CalibrationStore store{calibrations, PageSha256};
    std::optional<ModelPredictor> predictor{std::in_place, PageSha256};
    LidWatch lid;
    std::uint32_t lid_ms = 0;
    PageBattery battery;
    Logger logger{{load, air, kLoadProbe, bus, log, trips, sender, store, *predictor, lid, battery}};
    RadioKey new_key{};
    Calibration new_calibration;
    bool model_is_damaged = false;
    // For the display. Not measured yet after the power comes on.
    SensorReading last_load{0, SensorStatus::kNotMeasured, 0};
    Picture picture;
};

Device device;

}  // namespace

extern "C" {

// Returns a TripStatus. A new device has no trip yet.
TO_PAGE(boot) int boot() {
    device.keys.Load();
    return static_cast<int>(device.logger.Boot());
}

// The page writes a key here, and then calls pair. On the board it comes over the USB cable.
TO_PAGE(key_address) std::uint8_t* key_address() { return device.new_key.data(); }
TO_PAGE(pair) bool pair() { return device.keys.Change(device.new_key, false); }

// The switch at the lid, for a second. On the board a task looks at it all the time.
TO_PAGE(see_lid) void see_lid(int is_open) {
    for (int i = 0; i < 20; ++i, device.lid_ms += 50) {
        device.lid.Update(is_open == 0, device.lid_ms);
    }
}

// Starts a trip and erases the records of the last one. Returns a StartStatus.
TO_PAGE(start_trip) int start_trip(std::uint32_t profile, std::uint32_t seconds) {
    Trip trip;
    trip.unix_seconds = seconds;
    trip.clock_was_set = true;
    trip.simulated = true;
    trip.device_id = kDeviceId;
    trip.profile = static_cast<Profile>(profile);
    return static_cast<int>(device.logger.StartTrip(trip));
}

TO_PAGE(show_trip) void show_trip() {
    const Trip& trip = device.trips.Current();
    on_trip(trip.number, trip.unix_seconds, static_cast<std::uint32_t>(trip.profile),
            trip.limits.low, trip.limits.high);
}

// Loads the newest calibration of the load probe from flash, and passes its points to the page.
TO_PAGE(load_calibration) int load_calibration() {
    const StoreStatus status = device.logger.LoadCalibration();
    const StoredCalibration& stored = device.logger.LoadProbeCalibration();
    if (status == StoreStatus::kOk && stored.number != kNotCalibrated) {
        for (const CalibrationPoint& point : stored.calibration.points) {
            on_calibration_point(stored.number, point.measured, point.reference);
        }
    }
    return static_cast<int>(status);
}

TO_PAGE(measure_point) int measure_point(std::uint32_t index, std::int32_t reference) {
    return static_cast<int>(MeasurePoint(device.load, device.bus,
                                         static_cast<std::int16_t>(reference),
                                         device.new_calibration.points.at(index)));
}

TO_PAGE(store_calibration) int store_calibration(std::uint32_t seconds) {
    device.new_calibration.probe = kLoadProbe;
    device.new_calibration.unix_seconds = seconds;
    std::uint16_t number = 0;
    return static_cast<int>(device.store.Add(device.new_calibration, number));
}

TO_PAGE(measure) void measure(std::uint32_t seconds) {
    const Reading& reading = device.logger.Measure(seconds, true);
    device.last_load = reading.load;
    on_measured(seconds, reading.load.centi_celsius,
                static_cast<std::uint32_t>(reading.load.status), reading.load.calibration,
                reading.air.centi_celsius, static_cast<std::uint32_t>(reading.air.status),
                static_cast<std::uint32_t>(reading.alarm), static_cast<std::uint32_t>(reading.lid),
                reading.battery * kBatteryStepMillivolts);
}

// Returns 0 only when the reading is safely in flash.
TO_PAGE(store) int store() { return static_cast<int>(device.logger.Store()); }

// Sends what the gateway does not have yet. Returns a SendStatus.
TO_PAGE(send) int send() { return static_cast<int>(device.logger.Send()); }

// Looks ahead with the AI model. Returns whether there is a forecast.
TO_PAGE(look_ahead) int look_ahead() {
    device.logger.LookAhead();
    return device.logger.LastForecast() != nullptr;
}
// The expected load temperature, 15, 30, 45 or 60 minutes from now for index 0 to 3.
TO_PAGE(forecast) int forecast(std::uint32_t index) { return device.logger.LastForecast()->at(index); }
// Loads the AI model again, with or without its last byte.
TO_PAGE(load_model) void load_model(int damaged) {
    ModelBytes bytes = kForecastModel;
    bytes.size -= damaged ? 1 : 0;
    device.predictor.emplace(PageSha256, bytes);
    device.model_is_damaged = damaged != 0;
}
TO_PAGE(warning) int warning() { return static_cast<int>(device.logger.CurrentWarning()); }

// What the device does to get attention. The text is on its display.
TO_PAGE(sound) int sound() { return device.logger.Output().sound; }
TO_PAGE(light) int light() { return device.logger.Output().light; }
TO_PAGE(display) const char* display() { return device.logger.Output().text; }
// Draws the display of the logger, with the code that the board uses. The answer points to its dots:
// 144 lines of 21 bytes, the leftmost dot in the lowest bit, and a 1 is white.
TO_PAGE(draw_screen) const std::uint8_t* draw_screen() {
    ReadingFacts facts;
    facts.banner = device.logger.Output().text;
    facts.load = device.last_load;
    facts.trip = &device.trips.Current();
    const std::uint32_t next = device.log.NextSequence();
    const std::uint32_t confirmed = device.sender.ConfirmedUpTo();
    facts.not_sent = next > confirmed ? next - confirmed : 0;
    facts.lid_is_open = device.lid.IsOpen();
    facts.is_paired = device.sender.HasKey();
    facts.clock_is_set = true;
    facts.forecast_is_off = device.model_is_damaged;
    device.picture = Picture{};
    DrawReading(device.picture, facts);
    return device.picture.At(0).data();
}
TO_PAGE(acknowledge) void acknowledge() { device.logger.Alarms().Acknowledge(); }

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
