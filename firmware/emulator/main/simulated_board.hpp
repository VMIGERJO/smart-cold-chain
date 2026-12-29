#pragma once

#include <atomic>
#include <deque>
#include <mutex>
#include <string>

#include "cold_chain/logger_app.hpp"
#include "cold_chain/model_predictor.hpp"
#include "simulated_probes.hpp"
#include "simulated_sx1262.hpp"
#include "simulated_wire.hpp"
#include "test_bench.hpp"
#include "test_support.hpp"

// The same mock chips as in the tests on a laptop, connected to the bench.
class SimulatedBoard : public cold_chain::LoggerBoard {
public:
    SimulatedBoard();

    bool IsSimulated() const override { return true; }
    cold_chain::WirePin& ProbePin() override { return wire_; }
    cold_chain::Delay& ProbeDelay() override { return delay_; }
    cold_chain::ProbeNumberStore& ProbeStore() override { return numbers_; }
    RadioLibHal& RadioHal() override { return radio_; }
    cold_chain::DisplayPort& Display() override { return display_; }
    cold_chain::LineChannel& Cable() override { return cable_; }
    cold_chain::Predictor& Model() override { return model_; }
    cold_chain::BatteryGauge& Battery() override { return battery_; }
    void SetAlarmPins(const cold_chain::AlarmPins& pins) override;
    bool ButtonIsDown() override;
    bool LidContact() override { return !lid_is_open_; }
    void BeforeMinute() override;

private:
    class ProbeWait : public cold_chain::Delay {
    public:
        explicit ProbeWait(SimulatedProbes& probes) : probes_(probes) {}
        void WaitMs(std::uint32_t milliseconds) override;

    private:
        SimulatedProbes& probes_;
    };

    class Numbers : public cold_chain::ProbeNumberStore {
    public:
        cold_chain::ProbeNumbers Load() override;
        bool Save(const cold_chain::ProbeNumbers&) override { return false; }
    };

    // The simulated radio chip, with the clock of the emulated chip.
    class RadioChip : public SimulatedSx1262 {
    public:
        explicit RadioChip(TestBench& bench);

    protected:
        std::uint64_t Now() override;
        void Wait(std::uint64_t micros) override;
    };

    class DisplayWires : public cold_chain::DisplayPort {
    public:
        explicit DisplayWires(TestBench& bench) : bench_(bench) {}
        bool Send(const std::uint8_t* data, std::size_t size) override;

    private:
        TestBench& bench_;
    };

    class Keyboard : public cold_chain::LineChannel {
    public:
        explicit Keyboard(TestBench& bench) : bench_(bench) {}
        bool Send(const cold_chain::Line& line) override;
        bool Receive(cold_chain::Line& line, std::uint32_t) override;
        std::deque<std::string> typed;

    private:
        TestBench& bench_;
    };

    // The real model, that can be told to never finish.
    class HangingModel : public cold_chain::Predictor {
    public:
        HangingModel();
        bool Predict(const cold_chain::History& history, cold_chain::Forecast& out) override;
        volatile bool hangs = false;

    private:
        cold_chain::ModelPredictor model_;
    };

    struct ButtonPress {
        std::int64_t from;
        std::int64_t to;
    };

    TestBench bench_;
    SimulatedProbes probes_{1};
    SimulatedWire wire_{probes_, 2};
    ProbeWait delay_{probes_};
    Numbers numbers_;
    RadioChip radio_{bench_};
    DisplayWires display_{bench_};
    Keyboard cable_{bench_};
    HangingModel model_;
    FakeBattery battery_;
    std::atomic<bool> lid_is_open_{false};
    std::mutex button_mutex_;
    std::deque<ButtonPress> presses_;
};
