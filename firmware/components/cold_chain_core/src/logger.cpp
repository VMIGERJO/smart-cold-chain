#include "cold_chain/logger.hpp"

namespace cold_chain {
namespace {

// What the device has to know again after a restart.
class Recall : public RecordSink {
public:
    explicit Recall(History& history) : history_(history) {}
    void OnRecord(const Record& record) override {
        const Reading& reading = record.reading;
        alarm = reading.alarm;
        unix_seconds = reading.unix_seconds;
        battery_is_low = reading.battery_is_low;
        history_.Add(reading.unix_seconds, reading.load, reading.air);
    }
    Alarm alarm = Alarm::kNone;
    std::uint32_t unix_seconds = 0;
    bool battery_is_low = false;

private:
    History& history_;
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
    history_.Clear();
    has_forecast_ = false;
    Recall last(history_);
    if (parts_.log.ForEach(last) != LogStatus::kOk) {
        return TripStatus::kLogError;
    }
    alarms_ = AlarmMonitor(parts_.trips.Current().limits);
    alarms_.Resume(last.alarm);
    if (last.battery_is_low) {
        battery_.Resume(true);
    }
    last_stored_seconds_ = last.unix_seconds;
    warner_ = ForecastWarner(parts_.trips.Current().limits, {});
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
    // The battery first, while the radio has been quiet for a minute. The lid last, because the
    // switch needs a moment after a start.
    battery_.Measure(parts_.battery, reading_);
    MeasureTemperatures(parts_.load, parts_.air, parts_.delay, reading_);
    reading_.load = Correct(reading_.load, calibration_);
    reading_.alarm = on_trip_ ? alarms_.Update(reading_.load) : Alarm::kNone;
    reading_.lid = parts_.lid.Take();
    history_.Add(unix_seconds, reading_.load, reading_.air);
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

void Logger::LookAhead() {
    has_forecast_ = on_trip_ && parts_.predictor.Predict(history_, forecast_);
    if (on_trip_) {
        warner_.Update(LastForecast());
    }
}

Warning Logger::CurrentWarning() const {
    return alarms_.Current() == Alarm::kNone ? warner_.Current() : Warning::kNone;
}

Signals Logger::Output() const {
    Signals signals = alarms_.Output();
    switch (CurrentWarning()) {
        case Warning::kNone:
            if (alarms_.Current() == Alarm::kNone && battery_.IsLow()) {
                signals.text = "LOW BATTERY";
            }
            break;
        case Warning::kColdSoon:
            signals.text = "COLD SOON";
            break;
        case Warning::kWarmSoon:
            signals.text = "WARM SOON";
            break;
    }
    return signals;
}

}  // namespace cold_chain
