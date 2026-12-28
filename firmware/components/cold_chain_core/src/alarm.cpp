#include "cold_chain/alarm.hpp"

namespace cold_chain {

bool FindLimits(Profile profile, Limits& out) {
    switch (profile) {
        case Profile::kCold:
            out = {200, 800};
            return true;
        case Profile::kRedCells:
            out = {200, 600};
            return true;
        case Profile::kPlatelets:
            out = {2000, 2400};
            return true;
    }
    return false;
}

Alarm AlarmMonitor::Update(const SensorReading& load) {
    const Alarm next = Next(load);
    if (next != alarm_) {
        alarm_ = next;
        acknowledged_ = false;
    }
    return alarm_;
}

Alarm AlarmMonitor::Next(const SensorReading& load) {
    if (load.status != SensorStatus::kOk) {
        failed_ = failed_ < kFailedReadings ? failed_ + 1 : failed_;
        return alarm_ == Alarm::kNone && failed_ == kFailedReadings ? Alarm::kNoReading : alarm_;
    }
    failed_ = 0;
    const std::int16_t celsius = load.centi_celsius;
    if (celsius < limits_.low) {
        return Alarm::kTooCold;
    }
    if (celsius > limits_.high) {
        return Alarm::kTooWarm;
    }
    const bool still_cold = alarm_ == Alarm::kTooCold && celsius < limits_.low + kClearMargin;
    const bool still_warm = alarm_ == Alarm::kTooWarm && celsius > limits_.high - kClearMargin;
    return still_cold || still_warm ? alarm_ : Alarm::kNone;
}

void AlarmMonitor::Resume(Alarm alarm) {
    alarm_ = alarm;
    failed_ = 0;
    acknowledged_ = false;
}

Signals AlarmMonitor::Output() const {
    const bool on = alarm_ != Alarm::kNone;
    const char* text = "OK";
    switch (alarm_) {
        case Alarm::kNone:
            break;
        case Alarm::kTooCold:
            text = "TOO COLD";
            break;
        case Alarm::kTooWarm:
            text = "TOO WARM";
            break;
        case Alarm::kNoReading:
            text = "NO READING";
            break;
    }
    return {on && !acknowledged_, on, text};
}

}  // namespace cold_chain
