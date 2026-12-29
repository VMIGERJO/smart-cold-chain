// The gateway on a second board: receives the records of the logger that it is paired
// with, and hands them to the computer
// on its USB cable. See HostRecords for the lines.
#include <cstring>
#include <optional>

#include "cold_chain/board_radio.hpp"
#include "cold_chain/pairing.hpp"
#include "cold_chain/record_receiver.hpp"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_platform/chip_clock.hpp"
#include "esp_platform/partition_flash.hpp"
#include "esp_platform/psa_aes_gcm.hpp"
#include "esp_platform/psa_sha256.hpp"
#include "esp_platform/usb_lines.hpp"

using namespace cold_chain;

namespace {

constexpr char kTag[] = "gateway";
constexpr std::uint32_t kListenMs = 10'000;

const esp_partition_t& KeyPartition() {
    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(0x43), "radio");
    ESP_ERROR_CHECK(partition == nullptr ? ESP_ERR_NOT_FOUND : ESP_OK);
    return *partition;
}

// Executes the pairing commands that came over the cable. Returns whether there was one.
bool Pair(LineChannel& cable, RadioKeys& keys, std::uint32_t timeout_ms) {
    Line line;
    bool paired = false;
    while (cable.Receive(line, timeout_ms)) {
        timeout_ms = 0;
        std::array<char, kMaxLine + 1> command{};
        std::memcpy(command.data(), line.text.data(), line.size);
        PairingReply reply{};
        if (ExecutePairing(command.data(), keys, true, esp_platform::PsaSha256, reply)) {
            line.size = std::strlen(reply.data());
            std::memcpy(line.text.data(), reply.data(), line.size);
            cable.Send(line);
            paired = true;
        }
    }
    return paired;
}

}  // namespace

extern "C" void app_main() {
    StartBoardSpi();
    static BoardRadioHal hal;
    static LoraRadio radio(hal, kBoardRadioPins, LoraSettings{}, LoraRadio::AfterReceive::kStayAwake);
    static esp_platform::ChipTimer timer;
    static esp_platform::UsbLines usb;
    static HostRecords host(usb);
    static esp_platform::PartitionFlash flash(KeyPartition());
    static RadioKeys keys(flash, esp_platform::PsaSha256);
    if (!keys.Load()) {
        ESP_LOGE(kTag, "the radio key can't be read");
    }

    static std::optional<RecordReceiver> receiver;
    const auto start = [] {
        // It starts without saved airtime, so pairing again and again can't get round the limit.
        receiver.emplace(radio, keys, esp_platform::PsaAes256Gcm(), timer, host,
                         esp_platform::PsaSha256, LoraSettings{});
    };
    start();
    while (true) {
        // Without a key there is nothing to listen for.
        if (Pair(usb, keys, keys.HasKey() ? 0 : kListenMs)) {
            start();
        }
        if (keys.HasKey()) {
            receiver->Listen(kListenMs);
        }
    }
}
