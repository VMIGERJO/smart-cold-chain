#pragma once

#include "cold_chain/attention.hpp"
#include "cold_chain/console.hpp"
#include "cold_chain/forecast.hpp"
#include "cold_chain/host_records.hpp"
#include "cold_chain/lora_radio.hpp"
#include "cold_chain/pin_one_wire.hpp"
#include "cold_chain/sharp_display.hpp"

namespace cold_chain {

// What is connected to the chip. The real board fills this with pins, and the emulator with
// simulated parts. Everything above it is the same program.
class LoggerBoard {
public:
    LoggerBoard() = default;
    virtual ~LoggerBoard() = default;
    LoggerBoard(const LoggerBoard&) = delete;
    LoggerBoard& operator=(const LoggerBoard&) = delete;

    virtual bool IsSimulated() const = 0;
    virtual WirePin& ProbePin() = 0;
    virtual Delay& ProbeDelay() = 0;
    virtual ProbeNumberStore& ProbeStore() = 0;
    virtual RadioLibHal& RadioHal() = 0;
    virtual DisplayPort& Display() = 0;
    virtual LineChannel& Cable() = 0;
    virtual Predictor& Model() = 0;
    virtual BatteryGauge& Battery() = 0;

    // These three are called from another task than the rest.
    virtual void SetAlarmPins(const AlarmPins& pins) = 0;
    virtual bool ButtonIsDown() = 0;
    // The reed switch is closed, because the magnet in the lid is near.
    virtual bool LidContact() = 0;

    // Called before each measurement.
    virtual void BeforeMinute() {}
};

// The main program of the logger.
[[noreturn]] void RunLogger(LoggerBoard& board);

}  // namespace cold_chain
