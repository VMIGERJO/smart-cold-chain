#include "cold_chain/console.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "cold_chain/pairing.hpp"

namespace cold_chain {
namespace {

template <typename... Values>
void Print(Console::Reply& reply, const char* format, Values... values) {
    std::snprintf(reply.data(), reply.size(), format, values...);
}

const char* NameOf(CalibrationStatus status) {
    switch (status) {
        case CalibrationStatus::kOk:
            return "ok";
        case CalibrationStatus::kProbeFailed:
            return "the probe failed";
        case CalibrationStatus::kNotSteady:
            return "the temperature is still changing";
        case CalibrationStatus::kPointsTooClose:
            return "the points are too close, or not from cold to warm";
        case CalibrationStatus::kCorrectionTooLarge:
            return "the difference is too large";
        case CalibrationStatus::kNoDate:
            return "set the time first";
    }
    return "";
}

}  // namespace

void Console::Execute(const char* line, Reply& reply) {
    unsigned long long number = 0;
    double celsius = 0;
    int end = 0;
    PairingReply pairing{};
    const auto whole = [&] { return line[end] == '\0'; };

    if (std::strcmp(line, "status") == 0) {
        Status(reply);
    } else if (std::sscanf(line, "time %10llu%n", &number, &end) == 1 && whole() && number > 0 &&
               number <= UINT32_MAX) {
        parts_.clock.Set(static_cast<std::uint32_t>(number));
        Print(reply, "%s", "ok");
    } else if (std::strcmp(line, "probe load") == 0) {
        Remember(true, reply);
    } else if (std::strcmp(line, "probe air") == 0) {
        Remember(false, reply);
    } else if (std::sscanf(line, "trip %1llu%n", &number, &end) == 1 && number >= 1 &&
               number <= 3 && (whole() || std::strcmp(line + end, " erase") == 0)) {
        StartTrip(static_cast<unsigned>(number), !whole(), reply);
    } else if (std::sscanf(line, "point %1llu %lf%n", &number, &celsius, &end) == 2 && whole() &&
               number >= 1 && number <= 3 && std::abs(celsius) < 100) {
        MeasurePoint(static_cast<std::size_t>(number - 1), celsius, reply);
    } else if (std::strcmp(line, "calibrate") == 0) {
        Calibrate(reply);
    } else if (ExecutePairing(line, parts_.keys, false, parts_.sha256, pairing)) {
        Print(reply, "%s", pairing.data());
    } else {
        Print(reply, "%s", "unknown command");
    }
}

void Console::Status(Reply& reply) {
    const LogSummary summary = parts_.log.Summary();
    Print(reply,
          "trip %lu records %lu confirmed %lu torn %lu damaged %lu clock %s forecast %s lid %s "
          "battery %.2f radio %s",
          static_cast<unsigned long>(parts_.trips.Current().number),
          static_cast<unsigned long>(summary.records),
          static_cast<unsigned long>(parts_.sender.ConfirmedUpTo()),
          static_cast<unsigned long>(summary.torn_slots),
          static_cast<unsigned long>(summary.damaged_slots), parts_.clock.IsSet() ? "set" : "unset",
          parts_.predictor.IsOff() ? "off" : "on", parts_.lid.IsOpen() ? "open" : "closed",
          parts_.device.LastReading().battery * kBatteryStepMillivolts / 1000.0,
          parts_.keys.HasKey() ? "paired" : "unpaired");
}

void Console::Remember(bool load, Reply& reply) {
    ProbeId id{};
    if (!ReadProbeId(parts_.bus, id)) {
        Print(reply, "%s", "plug in exactly one probe");
        return;
    }
    ProbeNumbers numbers = parts_.numbers.Load();
    ProbeId& other = load ? numbers.air : numbers.load;
    if (other == id) {
        other = ProbeId{};
    }
    (load ? numbers.load : numbers.air) = id;
    if (!parts_.numbers.Save(numbers)) {
        Print(reply, "%s", "not saved");
        return;
    }
    Print(reply, "ok %02x%02x%02x%02x%02x%02x%02x%02x, restart to use it", id[0], id[1], id[2],
          id[3], id[4], id[5], id[6], id[7]);
}

void Console::StartTrip(unsigned profile, bool erase, Reply& reply) {
    switch (parts_.device.StartTrip(static_cast<Profile>(profile), erase)) {
        case StartStatus::kOk:
            Print(reply, "ok trip %lu", static_cast<unsigned long>(parts_.trips.Current().number));
            break;
        case StartStatus::kNotSent:
            Print(reply, "%s", "not every reading was sent. Add \"erase\" to lose them");
            break;
        case StartStatus::kFailed:
            Print(reply, "%s", "failed");
            break;
    }
}

void Console::MeasurePoint(std::size_t index, double celsius, Reply& reply) {
    CalibrationPoint& point = calibration_.points.at(index);
    const auto reference = static_cast<std::int16_t>(std::lround(celsius * 100));
    const CalibrationStatus status =
        cold_chain::MeasurePoint(parts_.load, parts_.delay, reference, point);
    if (status != CalibrationStatus::kOk) {
        Print(reply, "%s", NameOf(status));
        return;
    }
    points_done_ |= 1U << index;
    Print(reply, "ok the probe shows %.2f", point.measured / 100.0);
}

void Console::Calibrate(Reply& reply) {
    if (points_done_ != 0b111) {
        Print(reply, "%s", "measure the points 1, 2 and 3 first");
        return;
    }
    calibration_.probe = parts_.load_probe;
    calibration_.unix_seconds = parts_.clock.IsSet() ? parts_.clock.Seconds() : 0;
    std::uint16_t number = 0;
    const StoreStatus status = parts_.calibrations.Add(calibration_, number);
    if (status == StoreStatus::kRefused) {
        Print(reply, "%s", NameOf(Check(calibration_)));
    } else if (status != StoreStatus::kOk) {
        Print(reply, "%s", "not stored");
    } else {
        parts_.logger.LoadCalibration();
        points_done_ = 0;
        Print(reply, "ok calibration %u", static_cast<unsigned>(number));
    }
}

}  // namespace cold_chain
