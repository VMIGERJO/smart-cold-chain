#include "cold_chain/device.hpp"

#include "cold_chain/screens.hpp"

namespace cold_chain {
namespace {

Profile After(Profile profile) {
    switch (profile) {
        case Profile::kCold:
            return Profile::kRedCells;
        case Profile::kRedCells:
            return Profile::kPlatelets;
        case Profile::kPlatelets:
            break;
    }
    return Profile::kCold;
}

}  // namespace

void Device::Open() {
    trip_ = parts_.logger.Boot();
    if (trip_ == TripStatus::kOk) {
        counts_from_ = parts_.clock.IsSet() ? 0 : parts_.logger.LastStoredSeconds();
    }
}

void Device::Boot() {
    Open();
    if (trip_ == TripStatus::kNoTrip) {
        screen_ = Screen::kChoose;
    } else if (trip_ == TripStatus::kOk) {
        choice_ = parts_.trips.Current().profile;
    }
    parts_.alarm.Set(Output());
    Show();
}

std::uint32_t Device::Now() {
    return parts_.clock.Seconds() + (parts_.clock.IsSet() ? 0 : counts_from_);
}

Signals Device::Output() const {
    if (HasFault()) {
        // Without its memory the device doesn't know the limits, so it can't watch the load.
        return {!fault_seen_, true, "NO MEMORY"};
    }
    return parts_.logger.Output();
}

void Device::Minute() {
    if (HasFault()) {
        Open();
    }
    const Alarm before = parts_.logger.Alarms().Current();
    reading_ = parts_.logger.Measure(Now(), parts_.clock.IsSet());
    if (reading_.alarm != Alarm::kNone && reading_.alarm != before) {
        screen_ = Screen::kReading;  // an alarm is more important than a menu
    }
    parts_.alarm.Set(Output());
    Show();

    if (trip_ != TripStatus::kOk) {
        return;
    }
    stored_ = parts_.logger.Store();
    parts_.logger.Send();
    const std::uint32_t told = parts_.sender.TakeTime();
    // Only a clock that lost the time takes it from the gateway. A clock that runs stays as it is, so
    // that a computer with a wrong time can't move the records.
    if (told != 0 && !parts_.clock.IsSet()) {
        parts_.clock.Set(told);
    }
    Show();
    // Last, because this is the only step that may never return.
    parts_.logger.LookAhead();
    Show();
}

void Device::Second() {
    if (screen_ != Screen::kReading && trip_ != TripStatus::kNoTrip &&
        ++menu_seconds_ >= kMenuSeconds) {
        screen_ = Screen::kReading;
        Show();
    }
    if (parts_.lid.IsOpen() != lid_shown_) {
        Show();
    }
    parts_.display.KeepAlive();
}

StartStatus Device::StartTrip(Profile profile, bool even_if_not_sent) {
    if (HasFault() && !even_if_not_sent) {
        return StartStatus::kNotSent;  // the memory can't tell what is in it
    }
    Trip request;
    request.unix_seconds = Now();
    request.clock_was_set = parts_.clock.IsSet();
    request.simulated = parts_.simulated;
    request.device_id = parts_.device_id;
    request.profile = profile;
    const StartStatus status = parts_.logger.StartTrip(request, even_if_not_sent);
    if (status == StartStatus::kOk) {
        trip_ = TripStatus::kOk;
        stored_ = LogStatus::kOk;
        choice_ = profile;
        screen_ = Screen::kReading;
    } else if (status == StartStatus::kFailed) {
        // The old trip may be gone already. The next minute looks at what is left.
        trip_ = TripStatus::kFlashError;
        fault_seen_ = false;
    }
    parts_.alarm.Set(Output());
    Show();
    return status;
}

void Device::Handle(Press press) {
    if (press == Press::kNone) {
        return;
    }
    menu_seconds_ = 0;
    const bool is_long = press == Press::kLong;
    switch (screen_) {
        case Screen::kReading:
            if (is_long) {
                start_failed_ = false;
                screen_ = Screen::kChoose;
            } else {
                fault_seen_ = true;
                parts_.logger.Alarms().Acknowledge();
                parts_.alarm.Set(Output());
            }
            break;
        case Screen::kChoose:
            if (!is_long) {
                choice_ = After(choice_);
                break;
            }
            switch (StartTrip(choice_, false)) {
                case StartStatus::kOk:
                    break;
                case StartStatus::kNotSent:
                    screen_ = Screen::kLosing;
                    break;
                case StartStatus::kFailed:
                    start_failed_ = true;
                    break;
            }
            break;
        case Screen::kLosing:
            if (!is_long) {
                screen_ = Screen::kReading;
            } else if (StartTrip(choice_, true) != StartStatus::kOk) {
                start_failed_ = true;
                screen_ = Screen::kChoose;
            }
            break;
    }
    Show();
}

std::uint32_t Device::NotSent() const {
    const std::uint32_t next = parts_.log.NextSequence();
    const std::uint32_t confirmed = parts_.sender.ConfirmedUpTo();
    return next > confirmed ? next - confirmed : 0;
}

void Device::Show() {
    Picture picture;
    const std::uint32_t not_sent = NotSent();
    lid_shown_ = parts_.lid.IsOpen();
    switch (screen_) {
        case Screen::kReading: {
            ReadingFacts facts;
            facts.banner = Output().text;
            facts.load = reading_.load;
            facts.trip = trip_ == TripStatus::kOk ? &parts_.trips.Current() : nullptr;
            facts.not_sent = not_sent;
            facts.stored = stored_;
            facts.lid_is_open = lid_shown_;
            facts.is_paired = parts_.sender.HasKey();
            facts.clock_is_set = parts_.clock.IsSet();
            facts.forecast_is_off = parts_.predictor.IsOff();
            DrawReading(picture, facts);
            break;
        }
        case Screen::kChoose:
            DrawChoice(picture, choice_, start_failed_);
            break;
        case Screen::kLosing:
            DrawLoss(picture, HasFault() ? nullptr : &not_sent);
            break;
    }
    parts_.display.Show(picture);
}

}  // namespace cold_chain
