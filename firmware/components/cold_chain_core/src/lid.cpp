#include "cold_chain/lid.hpp"

namespace cold_chain {

void LidWatch::Update(bool contact, std::uint32_t now_ms) {
    if (!seen_ || contact != contact_) {
        seen_ = true;
        contact_ = contact;
        since_ = now_ms;
    }
    if (now_ms - since_ >= kSteadyMs) {
        state_ = contact ? Lid::kClosed : Lid::kOpened;
        if (!contact) {
            was_open_ = true;
        }
    }
}

Lid LidWatch::Take() {
    // Update sets the note again within 50 ms if the lid is still open.
    const bool was_open = was_open_.exchange(false);
    return was_open ? Lid::kOpened : state_.load();
}

}  // namespace cold_chain
