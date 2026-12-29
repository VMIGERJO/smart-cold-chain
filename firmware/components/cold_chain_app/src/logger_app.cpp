#include "cold_chain/logger_app.hpp"

#include <array>
#include <cstring>

#include "cold_chain/device.hpp"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_platform/chip_clock.hpp"
#include "esp_platform/partition_flash.hpp"
#include "esp_platform/psa_aes_gcm.hpp"
#include "esp_platform/psa_sha256.hpp"
#include "esp_pm.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "signals_task.hpp"

namespace cold_chain {
namespace {

constexpr char kTag[] = "logger";
constexpr std::int64_t kSecond = 1'000'000;
constexpr std::int64_t kMinute = 60 * kSecond;

// Keeps its contents through a restart. See GuardedPredictor.
RTC_NOINIT_ATTR std::uint32_t model_note;

std::uint64_t DeviceId() {
    std::uint8_t mac[8]{};
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
    std::uint64_t id = 0;
    for (const std::uint8_t byte : mac) {
        id = (id << 8U) | byte;
    }
    return id;
}

const esp_partition_t& Partition(int subtype, const char* name) {
    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(subtype), name);
    if (partition == nullptr) {
        ESP_LOGE(kTag, "no partition %s", name);
        ESP_ERROR_CHECK(ESP_ERR_NOT_FOUND);
    }
    return *partition;
}

void StartSettings() {
    esp_err_t status = nvs_flash_init();
    if (status == ESP_ERR_NVS_NO_FREE_PAGES || status == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // Only the probe numbers are in there, and without them the display says NO READING.
        ESP_ERROR_CHECK(nvs_flash_erase());
        status = nvs_flash_init();
    }
    ESP_ERROR_CHECK(status);
}

// Light sleep: the processor stops whenever every task waits, and the memory stays on.
void AllowSleep() {
#if CONFIG_PM_ENABLE
    esp_pm_config_t config{};
    config.max_freq_mhz = 80;
    config.min_freq_mhz = 80;
    config.light_sleep_enable = true;
    ESP_ERROR_CHECK(esp_pm_configure(&config));
#endif
}

// After hours without a gateway, sending can take a quarter of a minute. Each message takes a second
// or two at most, so the watchdog may start again for each. The display needs its signal meanwhile.
class WatchedRadio : public Radio {
public:
    WatchedRadio(Radio& radio, SharpDisplay& display) : radio_(radio), display_(display) {}

    bool Send(const Message& message) override {
        Tick();
        return radio_.Send(message);
    }
    bool Receive(Message& message, std::uint32_t timeout_ms) override {
        Tick();
        return radio_.Receive(message, timeout_ms);
    }

private:
    void Tick() {
        esp_task_wdt_reset();
        display_.KeepAlive();
    }

    Radio& radio_;
    SharpDisplay& display_;
};

void Answer(Console& console, LineChannel& cable) {
    Line line;
    while (cable.Receive(line, 0)) {
        esp_task_wdt_reset();
        std::array<char, kMaxLine + 1> command{};
        std::memcpy(command.data(), line.text.data(), line.size);
        Console::Reply reply{};
        console.Execute(command.data(), reply);
        line.size = std::strlen(reply.data());
        std::memcpy(line.text.data(), reply.data(), line.size);
        cable.Send(line);
    }
}

}  // namespace

void RunLogger(LoggerBoard& board) {
    // Everything is static: the main task has a small stack, and nothing here ever ends.
    if (esp_reset_reason() == ESP_RST_POWERON) {
        model_note = 0;
    }
    StartSettings();
    static esp_platform::PartitionFlash records(Partition(0x40, "records"));
    static esp_platform::PartitionFlash trip_flash(Partition(0x42, "trips"));
    static esp_platform::PartitionFlash calibration_flash(Partition(0x41, "calib"));
    static esp_platform::PartitionFlash key_flash(Partition(0x43, "radio"));
    static esp_platform::ChipClock clock;
    static esp_platform::ChipTimer timer;

    static const ProbeNumbers numbers = board.ProbeStore().Load();
    static PinOneWire bus(board.ProbePin());
    static Ds18b20 load(bus, numbers.load);
    static Ds18b20 air(bus, numbers.air);

    static SharpDisplay display(board.Display());
    static LoraRadio lora(board.RadioHal(), kBoardRadioPins, LoraSettings{},
                          LoraRadio::AfterReceive::kSleep);
    static WatchedRadio radio(lora, display);

    static RecordLog log(records, esp_platform::PsaSha256);
    static TripKeeper trips(trip_flash, log, esp_platform::PsaSha256);
    static RadioKeys keys(key_flash, esp_platform::PsaSha256);
    if (!keys.Load()) {
        ESP_LOGE(kTag, "the radio key can't be read, so nothing is sent");
    }
    static DeviceSeal seal(keys, esp_platform::PsaAes256Gcm());
    static RecordSender sender(log, radio, seal, timer, LoraSettings{});
    static CalibrationStore calibrations(calibration_flash, esp_platform::PsaSha256);
    static GuardedPredictor predictor(board.Model(), model_note);
    static SignalsTask signals(board);
    static Logger logger({load, air, numbers.load, board.ProbeDelay(), log, trips, sender,
                          calibrations, predictor, signals.Lid(), board.Battery()});
    static Device device({logger, log, trips, sender, predictor, clock, display, signals,
                          signals.Lid(), DeviceId(), board.IsSimulated()});
    static Console console({device, logger, trips, log, sender, predictor, clock, bus,
                            board.ProbeDelay(), load, numbers.load, calibrations,
                            board.ProbeStore(), signals.Lid(), keys, esp_platform::PsaSha256});

    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));
    signals.Start();
    device.Boot();
    ESP_LOGI(kTag, "started, reset reason %d, trip %lu, %lu records",
             static_cast<int>(esp_reset_reason()),
             static_cast<unsigned long>(trips.Current().number),
             static_cast<unsigned long>(log.Summary().records));
    AllowSleep();

    std::int64_t next_minute = esp_timer_get_time();
    std::int64_t next_second = next_minute;
    while (true) {
        esp_task_wdt_reset();
        if (esp_timer_get_time() >= next_minute) {
            board.BeforeMinute();
            device.Minute();
            next_minute += kMinute;
            if (next_minute < esp_timer_get_time()) {
                next_minute = esp_timer_get_time();  // too late already
            }
        }
        if (esp_timer_get_time() >= next_second) {
            device.Second();
            next_second = esp_timer_get_time() + kSecond;
        }
        Answer(console, board.Cable());
        const std::int64_t left = next_second - esp_timer_get_time();
        device.Handle(signals.WaitForPress(left > 0 ? static_cast<std::uint32_t>(left / 1000) : 0));
    }
}

}  // namespace cold_chain
