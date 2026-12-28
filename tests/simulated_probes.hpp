#pragma once

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "cold_chain/ds18b20.hpp"

// DS18B20 probes on one shared wire, with a clock that only moves when the code waits. Follows the
// command set in the datasheet, and throws std::logic_error on a command a probe does not know.
class SimulatedProbes : public cold_chain::OneWireBus, public cold_chain::Delay {
public:
    explicit SimulatedProbes(std::uint32_t seed) : random_(seed) {}

    void Add(const cold_chain::ProbeId& id, double celsius);
    void SetTemperature(const cold_chain::ProbeId& id, double celsius) {
        Find(id).celsius = celsius;
    }
    // A probe that is plugged back in starts again, and holds 85 °C until it has measured.
    void SetPlugged(const cold_chain::ProbeId& id, bool plugged);
    // The resolution saved in the probe, 9 to 12 bits. It takes effect when the probe starts.
    void SetSavedResolution(const cold_chain::ProbeId& id, unsigned bits);
    void IgnoreNextStart(const cold_chain::ProbeId& id) { Find(id).ignore_next_start = true; }
    // All probes lose power for a moment.
    void PowerCycle();
    // A short circuit: the wire reads 0 all the time.
    void SetShorted(bool shorted) { shorted_ = shorted; }
    void ShortAfterNextReset() { short_after_next_reset_ = true; }
    // Flips 1 to 3 random bits in each of the next `count` results sent over the wire.
    void CorruptNextResults(int count) { results_to_corrupt_ = count; }

    std::uint32_t WaitedMs() const { return now_ms_; }

    bool Reset() override;
    void WriteByte(std::uint8_t byte) override;
    std::uint8_t ReadByte() override;
    void WaitMs(std::uint32_t milliseconds) override { now_ms_ += milliseconds; }

private:
    struct Probe {
        cold_chain::ProbeId id{};
        double celsius = 0;
        bool plugged = true;
        bool ignore_next_start = false;
        std::uint8_t saved_config = 0x7F;
        std::uint16_t temperature = 0;
        std::uint8_t high = 0;
        std::uint8_t low = 0;
        std::uint8_t config = 0;
        bool measuring = false;
        std::uint16_t next_temperature = 0;
        std::uint32_t ready_at_ms = 0;

        void PowerOn();
    };
    enum class Phase { kIdle, kAddress, kCommand, kWriteSettings, kStatus, kSendResult };

    Probe& Find(const cold_chain::ProbeId& id);
    void Finish(Probe& probe) const;
    void StartMeasuring(Probe& probe);
    void PrepareResult();

    std::vector<Probe> probes_;
    std::mt19937 random_;
    std::uint32_t now_ms_ = 0;
    bool shorted_ = false;
    bool short_after_next_reset_ = false;
    int results_to_corrupt_ = 0;

    Phase phase_ = Phase::kIdle;
    std::vector<std::uint8_t> received_;
    std::vector<std::uint8_t> result_;
    std::size_t sent_ = 0;
    Probe* selected_ = nullptr;
};
