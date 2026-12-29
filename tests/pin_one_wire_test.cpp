// Cold chain M7: the 1-Wire signals on the pin, against a simulated wire that measures every pulse.
#include "cold_chain/pin_one_wire.hpp"

#include <gtest/gtest.h>

#include "cold_chain/ds18b20.hpp"
#include "simulated_probes.hpp"
#include "simulated_wire.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

ProbeId MakeProbeId(std::uint8_t n) {
    ProbeId id{0x28, n, 0, 0, 0, 0, 0, 0};
    id.back() = OneWireCrc(id.data(), id.size() - 1);
    return id;
}

class PinOneWireTest : public ::testing::TestWithParam<std::uint32_t> {
protected:
    PinOneWireTest() {
        probes.Add(id_1, -10.125);
        probes.Add(id_2, 21.5);
    }
    Reading Measure() {
        Reading reading;
        MeasureTemperatures(load, air, probes, reading);
        return reading;
    }

    const ProbeId id_1 = MakeProbeId(1);
    const ProbeId id_2 = MakeProbeId(2);
    SimulatedProbes probes{GetParam()};
    SimulatedWire wire{probes, GetParam()};
    PinOneWire bus{wire};
    Ds18b20 load{bus, id_1};
    Ds18b20 air{bus, id_2};
};

// The insulation breaks at the first pulse, and the wire never comes up again.
class BreakingWire : public WirePin {
public:
    void PullLow() override { broken = true; }
    void Release() override {}
    bool IsHigh() override { return !broken; }
    void WaitMicros(std::uint32_t) override {}
    void BeginExact() override {}
    void EndExact() override {}
    bool broken = false;
};

TEST(PinOneWire, CC06_AWireThatStaysLowIsNoAnswer) {
    BreakingWire wire;
    EXPECT_FALSE(PinOneWire(wire).Reset());
}

TEST_P(PinOneWireTest, CC06_MeasuresThroughThePin) {
    const Reading reading = Measure();
    EXPECT_EQ(reading.load, (SensorReading{-1013, SensorStatus::kOk}));
    EXPECT_EQ(reading.air, (SensorReading{2150, SensorStatus::kOk}));
}

TEST_P(PinOneWireTest, OtherTasksMayInterruptBetweenBits) {
    wire.SetInterruption(3'000);
    EXPECT_EQ(Measure().load, (SensorReading{-1013, SensorStatus::kOk}));
    // Interrupts wait no longer than one bit or one answer.
    EXPECT_LE(wire.LongestExact(), 70U);
}

TEST_P(PinOneWireTest, CC06_NoticesAMissingProbeAndAShortedWire) {
    probes.SetPlugged(id_1, false);
    Reading reading = Measure();
    EXPECT_EQ(reading.load.status, SensorStatus::kMissing);
    EXPECT_EQ(reading.air.status, SensorStatus::kOk);
    probes.SetPlugged(id_2, false);
    EXPECT_FALSE(bus.Reset());
    probes.SetPlugged(id_2, true);
    EXPECT_TRUE(bus.Reset());
    probes.SetShorted(true);
    EXPECT_FALSE(bus.Reset());
    reading = Measure();
    EXPECT_NE(reading.load.status, SensorStatus::kOk);
    EXPECT_NE(reading.air.status, SensorStatus::kOk);
}

TEST_P(PinOneWireTest, ReadsTheNumberOfOneProbeAtATime) {
    ProbeId id{};
    EXPECT_FALSE(ReadProbeId(bus, id));  // both answer
    probes.SetPlugged(id_1, false);
    ASSERT_TRUE(ReadProbeId(bus, id));
    EXPECT_EQ(id, id_2);
    probes.SetPlugged(id_2, false);
    EXPECT_FALSE(ReadProbeId(bus, id));
}

INSTANTIATE_TEST_SUITE_P(Seeds, PinOneWireTest, ::testing::Range(1U, 21U));

}  // namespace
