#pragma once

#include "cold_chain/lora_radio.hpp"

namespace cold_chain {

inline constexpr spi_host_device_t kBoardSpi = SPI2_HOST;

// Starts the SPI bus that the radio shares with the display, and switches the receiver on.
void StartBoardSpi();

class BoardRadioHal : public EspHal {
public:
    BoardRadioHal();
    // RadioLib calls this while it waits for the radio. One tick lets the chip sleep meanwhile.
    void yield() override;
};

}  // namespace cold_chain
