#pragma once

#include <cstdint>

#include "cold_chain/alarm.hpp"
#include "cold_chain/picture.hpp"
#include "cold_chain/record_log.hpp"
#include "cold_chain/trip.hpp"

namespace cold_chain {

// What the display of the logger shows. The three lines at the bottom hold the most urgent facts,
// and nothing blinks.
struct ReadingFacts {
    const char* banner = "";
    SensorReading load;
    const Trip* trip = nullptr;  // null without a trip that can be read
    std::uint32_t not_sent = 0;
    LogStatus stored = LogStatus::kOk;
    bool lid_is_open = false;
    bool is_paired = false;  // has a radio key
    bool clock_is_set = false;
    bool forecast_is_off = false;
};

void DrawReading(Picture& picture, const ReadingFacts& facts);

// The menu that chooses the limits of the next trip.
void DrawChoice(Picture& picture, Profile choice, bool start_failed);

// The question before readings are erased that the gateway does not have. `count` is null if the
// memory can't tell how many there are.
void DrawLoss(Picture& picture, const std::uint32_t* count);

}  // namespace cold_chain
