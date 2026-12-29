#pragma once

#include "cold_chain/line_reader.hpp"

namespace esp_platform {

// Lines over the USB port of the chip. The log goes to the serial pins, so nothing else is on it.
class UsbLines : public cold_chain::LineChannel {
public:
    UsbLines();
    bool Send(const cold_chain::Line& line) override;
    bool Receive(cold_chain::Line& line, std::uint32_t timeout_ms) override;

private:
    cold_chain::LineReader reader_;
};

}  // namespace esp_platform
