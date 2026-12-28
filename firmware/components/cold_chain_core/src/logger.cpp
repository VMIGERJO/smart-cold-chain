#include "cold_chain/logger.hpp"

namespace cold_chain {
namespace {

class LastAlarm : public RecordSink {
public:
    void OnRecord(const Record& record) override { alarm = record.reading.alarm; }
    Alarm alarm = Alarm::kNone;
};

}  // namespace

TripStatus Logger::Boot() {
    // Without its calibration the probe is less accurate, but any reading is better than none.
    LoadCalibration();
    const TripStatus status = parts_.trips.Resume();
    return status == TripStatus::kOk ? OpenTrip() : status;
}

StoreStatus Logger::LoadCalibration() {
    return parts_.calibrations.Find(parts_.load_probe, calibration_);
}

TripStatus Logger::OpenTrip() {
    LastAlarm last;
    if (parts_.log.ForEach(last) != LogStatus::kOk) {
        return TripStatus::kLogError;
    }
    alarms_ = AlarmMonitor(parts_.trips.Current().limits);
    alarms_.Resume(last.alarm);
    parts_.sender.SetTrip(parts_.trips.Current(), parts_.trips.Hash());
    on_trip_ = true;
    log_ready_ = true;
    return TripStatus::kOk;
}

StartStatus Logger::StartTrip(const Trip& request, bool even_if_not_sent) {
    if (on_trip_ && !even_if_not_sent && !parts_.sender.AllConfirmed()) {
        return StartStatus::kNotSent;
    }
    const bool started = parts_.trips.Start(request) == TripStatus::kOk;
    return started && OpenTrip() == TripStatus::kOk ? StartStatus::kOk : StartStatus::kFailed;
}

const Reading& Logger::Measure(std::uint32_t unix_seconds, bool clock_was_set) {
    reading_ = Reading{};
    reading_.unix_seconds = unix_seconds;
    reading_.clock_was_set = clock_was_set;
    reading_.device_id = parts_.trips.Current().device_id;
    MeasureTemperatures(parts_.load, parts_.air, parts_.delay, reading_);
    reading_.load = Correct(reading_.load, calibration_);
    reading_.alarm = on_trip_ ? alarms_.Update(reading_.load) : Alarm::kNone;
    return reading_;
}

LogStatus Logger::Store() {
    if (!on_trip_) {
        return LogStatus::kNotMounted;
    }
    if (!log_ready_) {
        const LogStatus mounted = parts_.log.Mount(parts_.trips.Hash());
        if (mounted != LogStatus::kOk) {
            return mounted;
        }
        log_ready_ = true;
    }
    const LogStatus status = parts_.log.Append(reading_);
    log_ready_ = status == LogStatus::kOk || status == LogStatus::kFull;
    return status;
}

SendStatus Logger::Send() {
    return on_trip_ ? parts_.sender.Run() : SendStatus::kUpToDate;
}

}  // namespace cold_chain
