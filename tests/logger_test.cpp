// Cold chain M4: the whole device, from probe to alarm, log and radio. On simulated parts.
#include "cold_chain/logger.hpp"

#include <gtest/gtest.h>

#include <memory>

#include "cold_chain/record_receiver.hpp"
#include "esp_platform/psa_aes_gcm.hpp"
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

// Answers what a test asks for, also things that a working model never says.
class FakePredictor : public Predictor {
public:
    bool Predict(const History& history, Forecast& out) override {
        seen = history;
        out.fill(celsius);
        return works;
    }
    std::int16_t celsius = 500;
    bool works = true;
    History seen;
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
              seal(test.device_keys, esp_platform::PsaAes256Gcm()),
              sender(log, test.device_radio, seal, test.waves, LoraSettings{}),
              store(test.calibration_flash, HostSha256),
              logger({load, air, kLoadProbe, test.probes, log, trips, sender, store,
                      test.predictor, test.lid, test.battery}) {}
        Ds18b20 load;
        Ds18b20 air;
        RecordLog log;
        TripKeeper trips;
        DeviceSeal seal;
        RecordSender sender;
        CalibrationStore store;
        Logger logger;
    };

    void SetUp() override {
        probes.Add(kLoadProbe, 5);
        probes.Add(kAirProbe, 21);
        ASSERT_TRUE(device_keys.Load());
        ASSERT_TRUE(device_keys.Change(TestKey(1), false));
        ASSERT_TRUE(gateway_keys.Load());
        ASSERT_TRUE(gateway_keys.Change(TestKey(1), true));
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
        device->logger.LookAhead();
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
    SimulatedFlash device_key_flash{2 * kSectorSize, 6};
    SimulatedFlash gateway_key_flash{2 * kSectorSize, 7};
    RadioKeys device_keys{device_key_flash, HostSha256};
    RadioKeys gateway_keys{gateway_key_flash, HostSha256};
    SimulatedProbes probes{4};
    SimulatedAir waves{LoraSettings{}, 5};
    SimulatedRadio device_radio{waves, SimulatedAir::kDevice};
    SimulatedRadio gateway_radio{waves, SimulatedAir::kGateway};
    Memory memory;
    FakePredictor predictor;
    FakeLid lid;
    FakeBattery battery;
    RecordReceiver receiver{gateway_radio, gateway_keys, esp_platform::PsaAes256Gcm(), waves,
                            memory,        HostSha256,   LoraSettings{}};
    std::unique_ptr<Running> device;
    std::uint32_t minute = 0;
    SendStatus sending = SendStatus::kUpToDate;
};

TEST_F(LoggerTest, StoresNothingWithoutATrip) {
    EXPECT_EQ(Minute(5), LogStatus::kNotMounted);
    EXPECT_EQ(CurrentAlarm(), Alarm::kNone);
    EXPECT_EQ(device->logger.LastForecast(), nullptr);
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
    Minute(5);  // the lost message used airtime too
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

TEST_F(LoggerTest, CC07_WarnsBeforeTheAlarm) {
    Start();
    predictor.celsius = 900;
    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(device->logger.CurrentWarning(), Warning::kNone);
        Minute(7);
    }
    EXPECT_EQ(device->logger.CurrentWarning(), Warning::kWarmSoon);
    EXPECT_STREQ(device->logger.Output().text, "WARM SOON");
    EXPECT_FALSE(device->logger.Output().sound);
    EXPECT_FALSE(device->logger.Output().light);
    Minute(8.5);
    EXPECT_EQ(device->logger.CurrentWarning(), Warning::kNone);
    EXPECT_STREQ(device->logger.Output().text, "TOO WARM");
    EXPECT_TRUE(device->logger.Output().sound);
}

// Every way in which a model can fail without stopping the processor.
TEST_F(LoggerTest, CC08_TheAlarmIsTheSameWhateverTheModelSays) {
    const std::vector<double> celsius{5, 7.9, 8.1, 7.9, 7.7, 1.9, 2.1, 2.3, 5};
    std::vector<std::vector<Alarm>> outcomes;
    for (const std::int16_t answer : {std::int16_t{500}, std::int16_t{INT16_MIN},
                                      std::int16_t{INT16_MAX}}) {
        for (const bool works : {true, false}) {
            predictor.celsius = answer;
            predictor.works = works;
            ASSERT_EQ(device->logger.StartTrip(MakeTrip(), true), StartStatus::kOk);
            for (const double value : celsius) {
                ASSERT_EQ(Minute(value), LogStatus::kOk);
                EXPECT_EQ(device->logger.Output().sound, CurrentAlarm() != Alarm::kNone);
            }
            outcomes.push_back(StoredAlarms());
        }
    }
    EXPECT_EQ(outcomes.front(),
              (std::vector<Alarm>{Alarm::kNone, Alarm::kNone, Alarm::kTooWarm, Alarm::kTooWarm,
                                  Alarm::kNone, Alarm::kTooCold, Alarm::kTooCold, Alarm::kNone,
                                  Alarm::kNone}));
    for (const auto& outcome : outcomes) {
        EXPECT_EQ(outcome, outcomes.front());
    }
}

TEST_F(LoggerTest, CC08_HasNoForecastWhenTheModelFails) {
    Start();
    Minute(5);
    ASSERT_NE(device->logger.LastForecast(), nullptr);
    predictor.works = false;
    Minute(5);
    EXPECT_EQ(device->logger.LastForecast(), nullptr);
}

TEST_F(LoggerTest, CC06_StoresTheLidAndTheBattery) {
    Start();
    Minute(5);
    lid.was_open = true;
    Minute(5);
    Minute(5);
    battery.works = false;
    Minute(5);
    Collector stored;
    ASSERT_EQ(device->log.ForEach(stored), LogStatus::kOk);
    ASSERT_EQ(stored.records.size(), 4U);
    EXPECT_EQ(stored.records[0].reading.lid, Lid::kClosed);
    EXPECT_EQ(stored.records[1].reading.lid, Lid::kOpened);
    EXPECT_EQ(stored.records[2].reading.lid, Lid::kClosed);
    EXPECT_EQ(stored.records[2].reading.battery, 206);
    EXPECT_EQ(stored.records[3].reading.battery, kBatteryNotMeasured);
}

TEST_F(LoggerTest, CC04_CC10_ALowBatteryWarnsInSilenceAndAfterEverythingElse) {
    Start();
    battery.millivolts = 4'300;
    for (int i = 0; i < 3; ++i) {
        EXPECT_STREQ(device->logger.Output().text, "OK");
        Minute(5);
    }
    EXPECT_STREQ(device->logger.Output().text, "LOW BATTERY");
    EXPECT_FALSE(device->logger.Output().sound);
    EXPECT_FALSE(device->logger.Output().light);
    predictor.celsius = 900;
    for (int i = 0; i < 3; ++i) {
        Minute(7);
    }
    EXPECT_STREQ(device->logger.Output().text, "WARM SOON");
    Minute(9);
    EXPECT_STREQ(device->logger.Output().text, "TOO WARM");
    EXPECT_TRUE(device->logger.Output().sound);
}

TEST_F(LoggerTest, CC04_TheLowBatteryWarningContinuesAfterARestart) {
    Start();
    battery.millivolts = 4'300;
    for (int i = 0; i < 3; ++i) {
        Minute(5);
    }
    Restart();
    ASSERT_EQ(device->logger.Boot(), TripStatus::kOk);
    EXPECT_STREQ(device->logger.Output().text, "LOW BATTERY");
    battery.millivolts = 5'370;
    Minute(5);
    EXPECT_STREQ(device->logger.Output().text, "OK");
}

TEST_F(LoggerTest, CC07_RemembersTheReadingsAfterARestart) {
    Start();
    Minute(5);
    Minute(6);
    Restart();
    ASSERT_EQ(device->logger.Boot(), TripStatus::kOk);
    minute += 3;
    Minute(7);
    ASSERT_EQ(predictor.seen.Size(), 6U);
    EXPECT_EQ(predictor.seen.Load(0), 700);
    EXPECT_EQ(predictor.seen.Load(1), History::kNone);
    EXPECT_EQ(predictor.seen.Load(4), 600);
    EXPECT_EQ(predictor.seen.Load(5), 500);
}

TEST_F(LoggerTest, CC07_ANewTripForgetsTheLastOne) {
    Start();
    predictor.celsius = 900;
    for (int i = 0; i < 4; ++i) {
        Minute(5);
    }
    ASSERT_EQ(device->logger.StartTrip(MakeTrip(), true), StartStatus::kOk);
    EXPECT_EQ(device->logger.CurrentWarning(), Warning::kNone);
    EXPECT_EQ(device->logger.LastForecast(), nullptr);
    Minute(5);
    EXPECT_EQ(predictor.seen.Size(), 1U);
}

}  // namespace
