// Cold chain on the chip: continues the current trip, or starts the first one, and adds a record
// every minute. No sensors are connected yet, so every reading is stored as missing.
#include "cold_chain/record_log.hpp"
#include "cold_chain/trip_keeper.hpp"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_platform/partition_flash.hpp"
#include "esp_platform/psa_sha256.hpp"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

using namespace cold_chain;

namespace {

constexpr char kTag[] = "logger";
constexpr auto kRecordsSubtype = static_cast<esp_partition_subtype_t>(0x40);
constexpr auto kTripsSubtype = static_cast<esp_partition_subtype_t>(0x42);
constexpr std::int64_t kMicrosPerSecond = 1'000'000;

std::uint64_t DeviceId() {
    std::uint8_t mac[8]{};
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
    std::uint64_t id = 0;
    for (const std::uint8_t byte : mac) {
        id = (id << 8U) | byte;
    }
    return id;
}

bool Mount(TripKeeper& trips, const RecordLog& log, std::uint64_t device_id) {
    const std::int64_t start = esp_timer_get_time();
    TripStatus status = trips.Resume();
    if (status == TripStatus::kNoTrip) {
        Trip first;
        first.unix_seconds = static_cast<std::uint32_t>(start / kMicrosPerSecond);
        first.device_id = device_id;
        status = trips.Start(first);
    }
    const LogSummary summary = log.Summary();
    ESP_LOGI(kTag, "trip %lu, status %d in %lld us: %lu records, %lu torn, %lu damaged, %u slots free",
             static_cast<unsigned long>(trips.Current().number), static_cast<int>(status),
             static_cast<long long>(esp_timer_get_time() - start),
             static_cast<unsigned long>(summary.records),
             static_cast<unsigned long>(summary.torn_slots),
             static_cast<unsigned long>(summary.damaged_slots),
             static_cast<unsigned>(log.FreeSlots()));
    return status == TripStatus::kOk;
}

}  // namespace

extern "C" void app_main() {
    const esp_partition_t* partition =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kRecordsSubtype, "records");
    const esp_partition_t* trips_partition =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kTripsSubtype, "trips");
    if (partition == nullptr || trips_partition == nullptr) {
        ESP_LOGE(kTag, "no records or trips partition");
        return;
    }
    static esp_platform::PartitionFlash flash(*partition);
    static RecordLog log(flash, esp_platform::PsaSha256);
    static esp_platform::PartitionFlash trips_flash(*trips_partition);
    static TripKeeper trips(trips_flash, log, esp_platform::PsaSha256);
    const std::uint64_t device_id = DeviceId();

    bool mounted = Mount(trips, log, device_id);
    while (true) {
        if (!mounted) {
            mounted = Mount(trips, log, device_id);
        }
        Reading reading;
        reading.unix_seconds =
            static_cast<std::uint32_t>(esp_timer_get_time() / kMicrosPerSecond);
        reading.device_id = device_id;
        const LogStatus status = log.Append(reading);
        if (status != LogStatus::kOk) {
            ESP_LOGE(kTag, "append failed: status %d", static_cast<int>(status));
            mounted = status == LogStatus::kFull;
        }
        vTaskDelay(pdMS_TO_TICKS(60'000));
    }
}
