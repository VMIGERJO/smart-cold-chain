#include "cold_chain/sharp_display.hpp"

#include <algorithm>

namespace cold_chain {
namespace {

// The bits of the first byte.
constexpr std::uint8_t kWriteLines = 0x01;
constexpr std::uint8_t kDirection = 0x02;

}  // namespace

std::uint8_t SharpDisplay::NextDirection() {
    direction_ = !direction_;
    return direction_ ? kDirection : 0;
}

bool SharpDisplay::Show(const Picture& picture) {
    std::size_t size = 1;
    for (int y = 0; y < Picture::kHeight; ++y) {
        const Picture::Line& line = picture.At(y);
        if (known_ && line == shown_.At(y)) {
            continue;
        }
        buffer_[size++] = static_cast<std::uint8_t>(y + 1);  // lines count from 1
        std::copy(line.begin(), line.end(), buffer_.begin() + static_cast<std::ptrdiff_t>(size));
        size += line.size();
        buffer_[size++] = 0;
    }
    if (size == 1) {
        return true;
    }
    buffer_[0] = static_cast<std::uint8_t>(kWriteLines | NextDirection());
    buffer_[size++] = 0;
    known_ = port_.Send(buffer_.data(), size);
    shown_ = picture;
    return known_;
}

bool SharpDisplay::KeepAlive() {
    const std::uint8_t bytes[] = {NextDirection(), 0};
    return port_.Send(bytes, sizeof(bytes));
}

}  // namespace cold_chain
