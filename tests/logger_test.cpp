// Cold chain M4: the whole device, from probe to alarm, log and radio. On simulated parts.
#include "cold_chain/logger.hpp"

#include <gtest/gtest.h>

#include <memory>

#include "cold_chain/record_receiver.hpp"
#include "sha256_host.hpp"
#include "simulated_flash.hpp"
#include "simulated_probes.hpp"
#include "simulated_radio.hpp"
#include "test_support.hpp"

using namespace cold_chain;

namespace {

class Memory : public ReceivedRecords {
public:
    bool Open(const Trip&, const Digest&, ReceivedUpTo&) override { return true; }
    bool Save(const RecordBytes&, const Digest&) override {
        ++saved;
        return true;
    }
    int saved = 0;
};

class LoggerTest : public ::testing::Test {
protected:
    // Everything that is gone when the power fails.
    struct Running {
        explicit Running(LoggerTest& test)
            : load(test.probes, kLoadProbe),
              air(test.probes, kAirProbe),
              log(test.records, HostSha256),
              trips(test.trip_flash, log, HostSha256),
              sender(log, test.device_radio, test.waves, LoraSettings{}),
              store(test.calibration_flash, HostSha256),
              logger({load, air, kLoadProbe, test.probes, log, trips, sender, store}) {}
        Ds18b20 load;
        Ds18b20 air;
        RecordLog log;
        TripKeeper trips;
        RecordSender sender;
        CalibrationStore store;
        Logger logger;
    };

    void SetUp() override {
        probes.Add(kLoadProbe, 5);
        probes.Add(kAirProbe, 21);
        waves.OnDeviceListens([this] { receiver.Listen(0); });
        Restart();
        ASSERT_EQ(device->logger.Boot(), TripStatus::kNoTrip);
    }
    void Restart() {
        records.RestorePower();
        probes.PowerCycle();
        device = std::make_unique<Running>(*this);
    }
    void Start(Profile profile = Profile::kCold) {
        ASSERT_EQ(device->logger.StartTrip(MakeTrip(profile)), StartStatus::kOk);
    }
    LogStatus Minute(double celsius) {
        waves.Advance(60'000'000);
        probes.SetTemperature(kLoadProbe, celsius);
        device->logger.Measure(1'800'000'000U + 60 * ++minute, true);
        const LogStatus status = device->logger.Store();
        sending = device->logger.Send();
        return status;
    }
    Alarm CurrentAlarm() { return device->logger.Alarms().Current(); }
    std::vector<Alarm> StoredAlarms() {
        Collector collector;
        EXPECT_EQ(device->log.ForEach(collector), LogStatus::kOk);
        std::vector<Alarm> alarms;
        for (const Record& record : collector.records) {
            alarms.push_back(record.reading.alarm);
        }
        return alarms;
    }

    SimulatedFlash records{kSectorSize, 1};  // room for 64 records
    SimulatedFlash trip_flash{2 * kSectorSize, 2};
    SimulatedFlash calibration_flash{kSectorSize, 3};
    SimulatedProbes probes{4};
    SimulatedAir waves{LoraSettings{}, 5};
    SimulatedRadio device_radio{waves, SimulatedAir::kDevice};
    SimulatedRadio gateway_radio{waves, SimulatedAir::kGateway};
    Memory memory;
    RecordReceiver receiver{gateway_radio, waves, memory, HostSha256, LoraSettings{},
                            MakeTrip().device_id};
    std::unique_ptr<Running> device;
    std::uint32_t minute = 0;
    SendStatus sending = SendStatus::kUpToDate;
};

TEST_F(LoggerTest, StoresNothingWithoutATrip) {
    EXPECT_EQ(Minute(5), LogStatus::kNotMounted);
    EXPECT_EQ(CurrentAlarm(), Alarm::kNone);
    EXPECT_TRUE(waves.Transmissions().empty());
}

TEST_F(LoggerTest, CC06_StoresTheAlarmWithTheReading) {
    Start();
    for (const double celsius : {5.0, 8.5, 7.9, 5.0, 1.5}) {
        ASSERT_EQ(Minute(celsius), LogStatus::kOk);
    }
    EXPECT_EQ(StoredAlarms(), (std::vector<Alarm>{Alarm::kNone, Alarm::kTooWarm, Alarm::kTooWarm,
                                                  Alarm::kNone, Alarm::kTooCold}));
}

TEST_F(LoggerTest, CC02_UsesTheLimitsOfTheTrip) {
    Start(Profile::kPlatelets);
    Minute(22);
    EXPECT_EQ(CurrentAlarm(), Alarm::kNone);
    Minute(5);
    EXPECT_EQ(CurrentAlarm(), Alarm::kTooCold);
}

// The alarm judges the corrected temperature.
TEST_F(LoggerTest, CC01_CC08_TheAlarmUsesTheCalibration) {
    std::uint16_t number = 0;
    ASSERT_EQ(device->store.Add(MakeCalibration(kLoadProbe), number), StoreStatus::kOk);
    Start();
    Minute(8.25);  // the probe is about 0.3 °C too high here
    EXPECT_EQ(CurrentAlarm(), Alarm::kTooWarm);
    ASSERT_EQ(device->logger.LoadCalibration(), StoreStatus::kOk);
    Minute(7.0);
    Minute(8.25);
    EXPECT_EQ(CurrentAlarm(), Alarm::kNone);
}

TEST_F(LoggerTest, CC08_TheAlarmContinuesAfterARestart) {
    Start();
    Minute(9);
    device->logger.Alarms().Acknowledge();
    Restart();
    ASSERT_EQ(device->logger.Boot(), TripStatus::kOk);
    EXPECT_EQ(CurrentAlarm(), Alarm::kTooWarm);
    EXPECT_TRUE(device->logger.Alarms().Output().sound);
    // Below the limit, but not far enough.
    Minute(7.9);
    EXPECT_EQ(CurrentAlarm(), Alarm::kTooWarm);
}

TEST_F(LoggerTest, CC08_TheAlarmWorksWithAFullLogAndABrokenRadio) {
    Start();
    for (int i = 0; i < 64; ++i) {
        ASSERT_EQ(Minute(5), LogStatus::kOk);
    }
    waves.SetInReach(false);
    waves.BreakNextSend();
    EXPECT_EQ(Minute(9), LogStatus::kFull);
    EXPECT_EQ(CurrentAlarm(), Alarm::kTooWarm);
    EXPECT_TRUE(device->logger.Alarms().Output().sound);
}

TEST_F(LoggerTest, CC05_KeepsStoringAfterAFlashError) {
    Start();
    Minute(5);
    records.CorruptNextWrite();
    EXPECT_EQ(Minute(9), LogStatus::kNotVerified);
    EXPECT_EQ(CurrentAlarm(), Alarm::kTooWarm);
    EXPECT_EQ(Minute(9), LogStatus::kOk);
    EXPECT_EQ(StoredAlarms(), (std::vector<Alarm>{Alarm::kNone, Alarm::kTooWarm}));
}

TEST_F(LoggerTest, CC05_DoesNotEraseRecordsThatWereNotSent) {
    Start();
    Minute(5);
    Minute(5);
    EXPECT_EQ(memory.saved, 2);
    waves.SetInReach(false);
    Minute(5);
    EXPECT_EQ(device->logger.StartTrip(MakeTrip()), StartStatus::kNotSent);
    EXPECT_EQ(device->trips.Current().number, 1U);
    EXPECT_EQ(StoredAlarms().size(), 3U);

    waves.SetInReach(true);
    Minute(5);
    EXPECT_EQ(sending, SendStatus::kUpToDate);
    EXPECT_EQ(device->logger.StartTrip(MakeTrip()), StartStatus::kOk);
    EXPECT_EQ(device->trips.Current().number, 2U);
    EXPECT_TRUE(StoredAlarms().empty());
}

TEST_F(LoggerTest, CC05_ErasesThemWhenSomeoneInsists) {
    Start();
    waves.SetInReach(false);
    Minute(9);
    EXPECT_EQ(device->logger.StartTrip(MakeTrip(), true), StartStatus::kOk);
    EXPECT_EQ(CurrentAlarm(), Alarm::kNone) << "the alarm belonged to the last trip";
    waves.SetInReach(true);
    Minute(5);
    Minute(5);
    EXPECT_EQ(memory.saved, 2);
}

TEST_F(LoggerTest, RefusesAnUnknownProfileAndContinues) {
    Start();
    Minute(5);
    Minute(5);
    EXPECT_EQ(device->logger.StartTrip(MakeTrip(static_cast<Profile>(9))), StartStatus::kFailed);
    EXPECT_EQ(Minute(5), LogStatus::kOk);
    EXPECT_EQ(StoredAlarms().size(), 3U);
}

}  // namespace
