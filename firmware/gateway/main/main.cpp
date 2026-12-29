// The gateway on a second board: receives the records of one logger, and hands them to the computer
// on its USB cable. See HostRecords for the lines.
#include "cold_chain/board_radio.hpp"
#include "cold_chain/record_receiver.hpp"
#include "esp_log.h"
#include "esp_platform/chip_clock.hpp"
#include "esp_platform/psa_sha256.hpp"
#include "esp_platform/usb_lines.hpp"

using namespace cold_chain;

namespace {

constexpr char kTag[] = "gateway";
constexpr std::uint32_t kListenMs = 10'000;

}  // namespace

extern "C" void app_main() {
    StartBoardSpi();
    static BoardRadioHal hal;
    static LoraRadio radio(hal, kBoardRadioPins, LoraSettings{}, LoraRadio::AfterReceive::kStayAwake);
    static esp_platform::ChipTimer timer;
    static esp_platform::UsbLines usb;
    static HostRecords host(usb);

    std::uint64_t device_id = 0;
    while (!FindDevice(radio, esp_platform::PsaSha256, kListenMs, device_id)) {
    }
    ESP_LOGI(kTag, "found device %016llX", static_cast<unsigned long long>(device_id));
    static RecordReceiver receiver(radio, timer, host, esp_platform::PsaSha256, LoraSettings{},
                                   device_id);
    while (true) {
        receiver.Listen(kListenMs);
    }
}
