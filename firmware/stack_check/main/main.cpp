// Proves that ESP-IDF, RadioLib, LiteRT for Microcontrollers and the record log compile and link
// into one program. Do not flash it: there is no trained model yet, so it cannot run.
#include <RadioLib.h>

#include "cold_chain/record_log.hpp"
#include "esp_platform/partition_flash.hpp"
#include "esp_platform/psa_sha256.hpp"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"

namespace {
constexpr std::size_t kArenaSize = 8 * 1024;
alignas(16) std::uint8_t arena[kArenaSize];
alignas(16) const std::uint8_t placeholder_model[64] = {};
}  // namespace

extern "C" void app_main() {
    // Pins of the XIAO ESP32S3 with Wio-SX1262, not yet checked on a board.
    static EspHal hal(7, 8, 9);
    static SX1262 radio = new Module(&hal, 41, 39, 42, 40);
    const int radio_state = radio.begin(ConfigLoRa_t{});

    static tflite::MicroMutableOpResolver<1> resolver;
    resolver.AddFullyConnected();
    static tflite::MicroInterpreter interpreter(tflite::GetModel(placeholder_model), resolver,
                                                arena, kArenaSize);
    const bool model_ready = interpreter.AllocateTensors() == kTfLiteOk;

    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(0x40), "records");
    if (partition != nullptr && model_ready && radio_state == RADIOLIB_ERR_NONE) {
        static esp_platform::PartitionFlash flash(*partition);
        static cold_chain::RecordLog log(flash, esp_platform::PsaSha256);
        log.Mount();
    }
}
