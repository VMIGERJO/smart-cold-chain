// The logger on the real board. The pins are chosen, but not yet checked on hardware.
#include "cold_chain/board_radio.hpp"
#include "cold_chain/logger_app.hpp"
#include "cold_chain/model_predictor.hpp"
#include "driver/gpio.h"
#include "esp_platform/adc_battery.hpp"
#include "esp_platform/chip_clock.hpp"
#include "esp_platform/gpio_wire_pin.hpp"
#include "esp_platform/nvs_probe_numbers.hpp"
#include "esp_platform/psa_sha256.hpp"
#include "esp_platform/spi_display_port.hpp"
#include "esp_platform/usb_lines.hpp"

using namespace cold_chain;

namespace {

constexpr gpio_num_t kBattery = GPIO_NUM_1;  // half the voltage of the pack
constexpr gpio_num_t kProbes = GPIO_NUM_2;
constexpr gpio_num_t kDisplaySelect = GPIO_NUM_3;
constexpr gpio_num_t kButton = GPIO_NUM_4;  // to ground while pressed
constexpr gpio_num_t kLight = GPIO_NUM_5;
constexpr gpio_num_t kBuzzer = GPIO_NUM_6;  // sounds while low
// To ground while the lid is closed. The pin where the serial console would listen, but nobody types
// there: commands come over USB.
constexpr gpio_num_t kLid = GPIO_NUM_44;

class XiaoBoard : public LoggerBoard {
public:
    XiaoBoard() {
        SetAlarmPins({});  // before they become outputs, so that the buzzer never gets a low level
        for (const gpio_num_t pin : {kLight, kBuzzer}) {
            gpio_config_t config{};
            config.pin_bit_mask = 1ULL << pin;
            config.mode = GPIO_MODE_OUTPUT;
            ESP_ERROR_CHECK(gpio_config(&config));
            gpio_sleep_sel_dis(pin);  // keep the level while the chip sleeps
        }
        for (const gpio_num_t pin : {kButton, kLid}) {
            gpio_config_t config{};
            config.pin_bit_mask = 1ULL << pin;
            config.mode = GPIO_MODE_INPUT;
            config.pull_up_en = GPIO_PULLUP_ENABLE;
            ESP_ERROR_CHECK(gpio_config(&config));
            gpio_sleep_sel_dis(pin);
        }
    }

    bool IsSimulated() const override { return false; }
    WirePin& ProbePin() override { return probe_pin_; }
    Delay& ProbeDelay() override { return delay_; }
    ProbeNumberStore& ProbeStore() override { return numbers_; }
    RadioLibHal& RadioHal() override { return radio_; }
    DisplayPort& Display() override { return display_; }
    LineChannel& Cable() override { return usb_; }
    Predictor& Model() override { return model_; }
    BatteryGauge& Battery() override { return battery_; }

    void SetAlarmPins(const AlarmPins& pins) final {
        gpio_set_level(kBuzzer, BuzzerLevel(pins));
        gpio_set_level(kLight, pins.light ? 1 : 0);
    }
    bool ButtonIsDown() override { return gpio_get_level(kButton) == 0; }
    bool LidContact() override { return gpio_get_level(kLid) == 0; }

private:
    esp_platform::GpioWirePin probe_pin_{kProbes};
    esp_platform::TaskDelay delay_;
    esp_platform::NvsProbeNumbers numbers_;
    BoardRadioHal radio_;
    esp_platform::SpiDisplayPort display_{kBoardSpi, kDisplaySelect};
    esp_platform::UsbLines usb_;
    esp_platform::AdcBattery battery_{kBattery};
    ModelPredictor model_{esp_platform::PsaSha256};
};

}  // namespace

extern "C" void app_main() {
    StartBoardSpi();
    static XiaoBoard board;
    RunLogger(board);
}
