#pragma once

#include <cstdint>

#include "cold_chain/alarm.hpp"
#include "cold_chain/calibration_store.hpp"
#include "cold_chain/ds18b20.hpp"
#include "cold_chain/record_log.hpp"
#include "cold_chain/record_sender.hpp"
#include "cold_chain/trip_keeper.hpp"

namespace cold_chain {

enum class StartStatus {
    kOk,
    kNotSent,  // the gateway does not have every record yet, and starting would erase them
    kFailed,
};

// What the device does every minute: measure, compare with the limits, store and send.
//
// The alarm comes before storing and sending, so it works when those fail (CC-08).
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

    // Measures, and updates the alarm. `unix_seconds` counts from power-on if the clock is not set.
    const Reading& Measure(std::uint32_t unix_seconds, bool clock_was_set);

    // Stores the last reading. After an error, the next call first looks through the log again.
    LogStatus Store();

    // Sends what the gateway does not have yet.
    SendStatus Send();

    AlarmMonitor& Alarms() { return alarms_; }
    const StoredCalibration& LoadProbeCalibration() const { return calibration_; }

private:
    TripStatus OpenTrip();

    Parts parts_;
    AlarmMonitor alarms_{Limits{}};
    StoredCalibration calibration_;
    Reading reading_;
    bool on_trip_ = false;
    bool log_ready_ = false;
};

}  // namespace cold_chain
