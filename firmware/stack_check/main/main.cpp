// Proves that ESP-IDF, RadioLib, LiteRT for Microcontrollers and the record log compile and link
// into one program, with the trained forecast. Do not flash it: the pins were never checked.
#include <RadioLib.h>

#include "cold_chain/model_predictor.hpp"
#include "cold_chain/record_log.hpp"
#include "esp_platform/partition_flash.hpp"
#include "esp_platform/psa_sha256.hpp"

extern "C" void app_main() {
    // Pins of the XIAO ESP32S3 with Wio-SX1262, not yet checked on a board.
    static EspHal hal(7, 8, 9);
    static SX1262 radio = new Module(&hal, 41, 39, 42, 40);
    const int radio_state = radio.begin(ConfigLoRa_t{});

    static cold_chain::ModelPredictor model(esp_platform::PsaSha256);
    cold_chain::Forecast forecast{};
    const bool model_ready = model.Ready() && !model.Predict(cold_chain::History{}, forecast);

    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(0x40), "records");
    if (partition != nullptr && model_ready && radio_state == RADIOLIB_ERR_NONE) {
        static esp_platform::PartitionFlash flash(*partition);
        static cold_chain::RecordLog log(flash, esp_platform::PsaSha256);
        log.Mount();
    }
}
