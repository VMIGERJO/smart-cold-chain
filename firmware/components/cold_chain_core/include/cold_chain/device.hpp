#pragma once

#include <cstdint>

#include "cold_chain/attention.hpp"
#include "cold_chain/guarded_predictor.hpp"
#include "cold_chain/logger.hpp"
#include "cold_chain/picture.hpp"
#include "cold_chain/sharp_display.hpp"

namespace cold_chain {

// The time of day. It keeps running through a restart, but not without power.
class WallClock {
public:
    WallClock() = default;
    virtual ~WallClock() = default;
    WallClock(const WallClock&) = delete;
    WallClock& operator=(const WallClock&) = delete;

    virtual bool IsSet() = 0;
    // Since 1970, or since the device got power if the clock is not set.
    virtual std::uint32_t Seconds() = 0;
    virtual void Set(std::uint32_t unix_seconds) = 0;
};

// The whole logger as a person sees it: one button, a display, a buzzer and a light around Logger.
// It calls no hardware, so the laptop, the emulator and the board run the same code.
class Device {
public:
    struct Parts {
        Logger& logger;
        RecordLog& log;
        TripKeeper& trips;
        RecordSender& sender;
        const GuardedPredictor& predictor;
        WallClock& clock;
        SharpDisplay& display;
        AlarmOutput& alarm;
        LidSensor& lid;
        std::uint64_t device_id;
        bool simulated;  // noted in every trip
    };

    // The parts must outlive the device.
    explicit Device(const Parts& parts) : parts_(parts) {}

    // Call once after every start.
    void Boot();

    // Call every minute. Measures, gives the alarm, stores, sends and looks ahead, in that order.
    void Minute();

    // Call every second.
    void Second();

    void Handle(Press press);

    // Starts a trip with these limits. Refuses if readings of the last trip were never sent, unless
    // told to erase them.
    StartStatus StartTrip(Profile profile, bool even_if_not_sent);

    // The time for a record. Without a clock it counts on from the last stored record.
    std::uint32_t Now();

    // Has no temperature yet before the first minute.
    const Reading& LastReading() const { return reading_; }

    // The alarm, or what else needs attention.
    Signals Output() const;

private:
    enum class Screen { kReading, kChoose, kLosing };

    // Someone who walks away from the menu gets the temperature back.
    static constexpr int kMenuSeconds = 30;

    // The current trip can't be read, so nothing can be stored either.
    bool HasFault() const { return trip_ != TripStatus::kOk && trip_ != TripStatus::kNoTrip; }
    void Open();
    void Show();
    std::uint32_t NotSent() const;

    Parts parts_;
    TripStatus trip_ = TripStatus::kNoTrip;
    bool fault_seen_ = false;
    Reading reading_;
    LogStatus stored_ = LogStatus::kOk;
    std::uint32_t counts_from_ = 0;

    Screen screen_ = Screen::kReading;
    Profile choice_ = Profile::kCold;
    bool start_failed_ = false;
    int menu_seconds_ = 0;
    bool lid_shown_ = false;  // as open
};

}  // namespace cold_chain
