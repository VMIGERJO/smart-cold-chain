#include "cold_chain/device.hpp"

#include <cstdio>
#include <cstdlib>

namespace cold_chain {
namespace {

using Text = char[24];

constexpr int kMargin = 4;

// The largest letters that fit, up to `scale`.
void Banner(Picture& picture, const char* text) {
    picture.Fill(0, 0, Picture::kWidth, 33, true);
    const int scale = Picture::TextWidth(text, 3) <= Picture::kWidth - 2 * kMargin ? 3 : 2;
    picture.Text((Picture::kWidth - Picture::TextWidth(text, scale)) / 2, scale == 3 ? 6 : 10, scale,
                 text, false);
}

// One of the three lines at the bottom.
void BottomLine(Picture& picture, int line, const char* text) {
    picture.Text(kMargin / 2, 84 + 20 * line, 2, text);
}

const char* NameOf(Profile profile) {
    switch (profile) {
        case Profile::kCold:
            return "COLD STORAGE";
        case Profile::kRedCells:
            return "RED CELLS";
        case Profile::kPlatelets:
            return "PLATELETS";
    }
    return "";
}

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

void PrintLimits(Text& out, const char* before, const Limits& limits) {
    std::snprintf(out, sizeof(out), "%s%d TO %d", before, limits.low / 100, limits.high / 100);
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
        fault_seen_ = fault_seen_ && HasFault();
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
    // Messages are not signed, so a clock that runs is never changed by one.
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
    switch (screen_) {
        case Screen::kReading:
            DrawReading(picture);
            break;
        case Screen::kChoose:
            DrawChoose(picture);
            break;
        case Screen::kLosing:
            DrawLosing(picture);
            break;
    }
    parts_.display.Show(picture);
}

void Device::DrawReading(Picture& picture) const {
    Banner(picture, Output().text);
    Text text = "--.-";
    if (reading_.load.status == SensorStatus::kOk) {
        const int tenths = (std::abs(reading_.load.centi_celsius) + 5) / 10;
        std::snprintf(text, sizeof(text), "%s%d.%d",
                      reading_.load.centi_celsius < 0 && tenths > 0 ? "-" : "", tenths / 10,
                      tenths % 10);
    }
    picture.Text(kMargin, 41, 5, text);
    picture.Text(Picture::kWidth - 14, 41, 2, "C");

    if (trip_ != TripStatus::kOk) {
        return;
    }
    PrintLimits(text, "LIMIT ", parts_.trips.Current().limits);
    BottomLine(picture, 0, text);
    const std::uint32_t waiting = NotSent();
    if (waiting == 0) {
        BottomLine(picture, 1, "ALL SENT");
    } else {
        std::snprintf(text, sizeof(text), "%lu NOT SENT", static_cast<unsigned long>(waiting));
        BottomLine(picture, 1, text);
    }
    if (stored_ != LogStatus::kOk) {
        BottomLine(picture, 2, stored_ == LogStatus::kFull ? "MEMORY FULL" : "NOT STORED");
    } else if (!parts_.clock.IsSet()) {
        BottomLine(picture, 2, "CLOCK NOT SET");
    } else if (parts_.predictor.IsOff()) {
        BottomLine(picture, 2, "NO FORECAST");
    } else {
        std::snprintf(text, sizeof(text), "TRIP %lu",
                      static_cast<unsigned long>(parts_.trips.Current().number));
        BottomLine(picture, 2, text);
    }
}

void Device::DrawChoose(Picture& picture) const {
    Banner(picture, start_failed_ ? "TRY AGAIN" : "LIMITS?");
    Limits limits;
    FindLimits(choice_, limits);
    Text text;
    PrintLimits(text, "", limits);
    picture.Text(kMargin, 42, 3, text);
    picture.Text(kMargin, 70, 2, NameOf(choice_));
    BottomLine(picture, 1, "PRESS: NEXT");
    BottomLine(picture, 2, "HOLD: START");
}

void Device::DrawLosing(Picture& picture) const {
    Banner(picture, "NOT SENT");
    Text text;
    if (HasFault()) {
        std::snprintf(text, sizeof(text), "OLD READINGS");
    } else {
        std::snprintf(text, sizeof(text), "%lu READINGS", static_cast<unsigned long>(NotSent()));
    }
    picture.Text(kMargin, 44, 2, text);
    picture.Text(kMargin, 64, 2, "WILL BE LOST");
    BottomLine(picture, 1, "PRESS: BACK");
    BottomLine(picture, 2, "HOLD: ERASE");
}

}  // namespace cold_chain
