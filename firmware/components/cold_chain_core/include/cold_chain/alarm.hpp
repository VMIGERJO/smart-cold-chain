#pragma once

#include <cstdint>

#include "cold_chain/record.hpp"

namespace cold_chain {

// Hundredths of a degree Celsius. The limits themselves are still allowed.
struct Limits {
    std::int16_t low = 0;
    std::int16_t high = 0;

    bool operator==(const Limits& other) const { return low == other.low && high == other.high; }
};

// What the load needs (CC-02). Stored in flash: add values, never renumber them.
enum class Profile : std::uint8_t {
    kCold = 1,       // cold storage, 2 to 8 °C
    kRedCells = 2,   // red cells and whole blood, 2 to 6 °C
    kPlatelets = 3,  // 20 to 24 °C
};

// Returns false if there is no such profile.
bool FindLimits(Profile profile, Limits& out);

// An alarm ends only when the load is this far inside the limits again. Otherwise it would start
// and stop with every small change around a limit.
inline constexpr std::int16_t kClearMargin = 20;

// The alarm for a failing probe waits for this many readings in a row, because one can go wrong
// without a lasting cause.
inline constexpr int kFailedReadings = 3;

// What the device should do to get attention (CC-10). The text is short enough for the display.
struct Signals {
    bool sound = false;
    bool light = false;
    const char* text = "";
};

// The threshold alarm (CC-08). It compares each reading with the limits and uses nothing else, so
// that it keeps working when storage, radio or prediction fail.
class AlarmMonitor {
public:
    explicit AlarmMonitor(const Limits& limits) : limits_(limits) {}

    // Call for every load reading, before it is stored. A temperature outside the limits gives an
    // alarm at once. While the probe fails, a temperature alarm stays on.
    Alarm Update(const SensorReading& load);

    // After a restart: continues with the alarm of the last stored record. The sound starts again.
    void Resume(Alarm alarm);

    // Someone has seen the alarm. Stops the sound until another alarm starts; light and text stay.
    void Acknowledge() { acknowledged_ = true; }

    Alarm Current() const { return alarm_; }
    Signals Output() const;

private:
    Alarm Next(const SensorReading& load);

    Limits limits_;
    Alarm alarm_ = Alarm::kNone;
    int failed_ = 0;
    bool acknowledged_ = false;
};

}  // namespace cold_chain
