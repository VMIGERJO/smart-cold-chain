#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/picture.hpp"

namespace cold_chain {

// Sends bytes to the display, lowest bit first, while its select pin is high. The chip and the test
// simulator each implement this.
class DisplayPort {
public:
    DisplayPort() = default;
    virtual ~DisplayPort() = default;
    DisplayPort(const DisplayPort&) = delete;
    DisplayPort& operator=(const DisplayPort&) = delete;

    virtual bool Send(const std::uint8_t* data, std::size_t size) = 0;
};

// The Sharp LS013B7DH05, a display that remembers its picture and needs hardly any power for it.
class SharpDisplay {
public:
    // `port` must outlive the display.
    explicit SharpDisplay(DisplayPort& port) : port_(port) {}

    // Sends the lines that changed. After a failure, or a start, that is all of them.
    bool Show(const Picture& picture);

    // Call every second. The voltage over the liquid crystal has to change direction regularly, or
    // it slowly gets damaged.
    bool KeepAlive();

private:
    static constexpr std::size_t kLineSize = std::tuple_size<Picture::Line>::value;
    // The command, then each line with its number and an empty byte, then another empty byte.
    static constexpr std::size_t kLargest =
        1 + static_cast<std::size_t>(Picture::kHeight) * (kLineSize + 2) + 1;

    std::uint8_t NextDirection();

    DisplayPort& port_;
    Picture shown_;
    bool known_ = false;  // whether the display shows `shown_`
    bool direction_ = false;
    std::array<std::uint8_t, kLargest> buffer_{};
};

}  // namespace cold_chain
