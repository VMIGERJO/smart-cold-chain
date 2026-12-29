#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cold_chain/calibration_store.hpp"
#include "cold_chain/device.hpp"
#include "cold_chain/ds18b20.hpp"
#include "cold_chain/one_wire_bus.hpp"

namespace cold_chain {

// Which probe is in the load and which one is outside. Kept in the memory of the device.
struct ProbeNumbers {
    ProbeId load{};
    ProbeId air{};
};

class ProbeNumberStore {
public:
    ProbeNumberStore() = default;
    virtual ~ProbeNumberStore() = default;
    ProbeNumberStore(const ProbeNumberStore&) = delete;
    ProbeNumberStore& operator=(const ProbeNumberStore&) = delete;

    // Leaves out what was never saved.
    virtual ProbeNumbers Load() = 0;
    virtual bool Save(const ProbeNumbers& numbers) = 0;
};

// Commands over the USB cable, for work at a desk: one line of text each, with one line back.
//
//   status                 what the device is doing
//   time <seconds>         sets the clock, in seconds since 1970
//   probe load|air         remembers the number of the only probe that is plugged in. Used after a
//                          restart
//   trip <1|2|3> [erase]   starts a trip with that profile. "erase" also loses unsent readings
//   point <1|2|3> <°C>     measures one calibration point, beside a thermometer that shows this
//   calibrate              stores the three points
//   key <64 digits>        the radio key. See ExecutePairing
class Console {
public:
    using Reply = std::array<char, 160>;

    struct Parts {
        Device& device;
        Logger& logger;
        TripKeeper& trips;
        RecordLog& log;
        RecordSender& sender;
        const GuardedPredictor& predictor;
        WallClock& clock;
        OneWireBus& bus;
        Delay& delay;
        Ds18b20& load;
        const ProbeId& load_probe;
        CalibrationStore& calibrations;
        ProbeNumberStore& numbers;
        LidSensor& lid;
        RadioKeys& keys;
        Sha256 sha256;
    };

    // The parts must outlive the console.
    explicit Console(const Parts& parts) : parts_(parts) {}

    // `line` without its line end. The reply ends with a zero.
    void Execute(const char* line, Reply& reply);

private:
    void Status(Reply& reply);
    void Remember(bool load, Reply& reply);
    void StartTrip(unsigned profile, bool erase, Reply& reply);
    void MeasurePoint(std::size_t index, double celsius, Reply& reply);
    void Calibrate(Reply& reply);

    Parts parts_;
    Calibration calibration_;
    unsigned points_done_ = 0;  // one bit for each
};

}  // namespace cold_chain
