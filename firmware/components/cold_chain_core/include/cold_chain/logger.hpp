#pragma once

#include <cstdint>

#include "cold_chain/alarm.hpp"
#include "cold_chain/battery.hpp"
#include "cold_chain/calibration_store.hpp"
#include "cold_chain/ds18b20.hpp"
#include "cold_chain/forecast.hpp"
#include "cold_chain/history.hpp"
#include "cold_chain/lid.hpp"
#include "cold_chain/record_log.hpp"
#include "cold_chain/record_sender.hpp"
#include "cold_chain/trip_keeper.hpp"

namespace cold_chain {

enum class StartStatus {
    kOk,
    kNotSent,  // the gateway does not have every record yet, and starting would erase them
    kFailed,
};

// What the device does every minute: measure, compare with the limits, store, send and look ahead.
//
// The alarm comes first and the prediction last, so the alarm works when anything after it fails
// (CC-08).
class Logger {
public:
    struct Parts {
        Ds18b20& load;
        Ds18b20& air;
        const ProbeId& load_probe;
        Delay& delay;
        RecordLog& log;
        TripKeeper& trips;
        RecordSender& sender;
        CalibrationStore& calibrations;
        Predictor& predictor;
        LidSensor& lid;
        BatteryGauge& battery;
    };

    // The parts must outlive the logger.
    explicit Logger(const Parts& parts) : parts_(parts) {}

    // Call after every start. Continues the trip and its alarm. Returns kNoTrip on a new device.
    TripStatus Boot();

    // Reads the calibration of the load probe from flash. Boot does this too.
    StoreStatus LoadCalibration();

    // Starts a trip and erases the records of the last one. Without `even_if_not_sent` it refuses
    // if the gateway has not confirmed them all. Number and limits are filled in.
    StartStatus StartTrip(const Trip& request, bool even_if_not_sent = false);

    // Measures the temperatures, the battery and the lid, and updates the alarm. `unix_seconds` counts from power-on if the clock is not set.
    const Reading& Measure(std::uint32_t unix_seconds, bool clock_was_set);

    // Stores the last reading. After an error, the next call first looks through the log again.
    LogStatus Store();

    // Sends what the gateway does not have yet.
    SendStatus Send();

    // Predicts the load temperature from the readings of this trip, and updates the warning.
    // Nothing else depends on the result. Call it after storing and sending.
    void LookAhead();

    AlarmMonitor& Alarms() { return alarms_; }
    // Null without a forecast.
    const Forecast* LastForecast() const { return has_forecast_ ? &forecast_ : nullptr; }
    // A warning that a limit is coming. During an alarm there is none, because it has come.
    Warning CurrentWarning() const;
    // The signals of the alarm. Without one, the text can show a warning, in silence: first that a
    // limit is coming, then that the battery is almost empty.
    Signals Output() const;
    bool BatteryIsLow() const { return battery_.IsLow(); }

    // The time in the last record of this trip when the device started, or 0.
    std::uint32_t LastStoredSeconds() const { return last_stored_seconds_; }

    const StoredCalibration& LoadProbeCalibration() const { return calibration_; }

private:
    TripStatus OpenTrip();

    Parts parts_;
    AlarmMonitor alarms_{Limits{}};
    BatteryWatch battery_;
    StoredCalibration calibration_;
    Reading reading_;
    History history_;
    ForecastWarner warner_{Limits{}, {}};
    Forecast forecast_{};
    std::uint32_t last_stored_seconds_ = 0;
    bool has_forecast_ = false;
    bool on_trip_ = false;
    bool log_ready_ = false;
};

}  // namespace cold_chain
