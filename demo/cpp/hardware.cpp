// The simulated hardware of the demo: the same flash, probe and radio simulators that the tests use.
#include <algorithm>
#include <array>
#include <optional>

#include "cool_box.hpp"
#include "simulated_flash.hpp"
#include "simulated_probes.hpp"
#include "simulated_radio.hpp"
#include "test_support.hpp"

#define TO_PAGE(name) __attribute__((export_name(#name), used))

namespace {

std::optional<SimulatedFlash> flash;
std::optional<SimulatedProbes> probes;
std::optional<SimulatedAir> air;
std::optional<CoolBox> box;
std::array<std::uint8_t, 256> transfer{};  // the page copies flash data and messages through here

constexpr double kMicrosPerMinute = 60e6;

enum WriteResult { kFailed = 0, kDone = 1, kPowerCut = 2 };

template <typename Operation>
int Attempt(Operation operation) {
    try {
        return operation() ? kDone : kFailed;
    } catch (const PowerCut&) {
        return kPowerCut;
    }
}

}  // namespace

extern "C" {

TO_PAGE(create) void create(std::uint32_t sectors, std::uint32_t seed) {
    flash.emplace(sectors * cold_chain::kSectorSize, seed);
    probes.emplace(seed);
    air.emplace(cold_chain::LoraSettings{}, seed);
    probes->Add(kLoadProbe, 0);
    probes->Add(kAirProbe, 0);
}

TO_PAGE(transfer_address) std::uint8_t* transfer_address() { return transfer.data(); }

TO_PAGE(flash_size) std::uint32_t flash_size() { return flash->Size(); }
TO_PAGE(flash_read) int flash_read(std::uint32_t offset, std::uint32_t size) {
    return size <= transfer.size() && flash->Read(offset, transfer.data(), size);
}
TO_PAGE(flash_write) int flash_write(std::uint32_t offset, std::uint32_t size) {
    return Attempt([=] {
        return size <= transfer.size() && flash->Write(offset, transfer.data(), size);
    });
}
TO_PAGE(flash_erase) int flash_erase(std::uint32_t offset) {
    return Attempt([=] { return flash->EraseSector(offset); });
}
TO_PAGE(illegal_writes) std::uint32_t illegal_writes() { return flash->IllegalWrites(); }

TO_PAGE(cut_power_after) void cut_power_after(std::uint32_t steps) { flash->CutPowerAfter(steps); }
TO_PAGE(restore_power) void restore_power() {
    flash->RestorePower();
    probes->PowerCycle();
}

TO_PAGE(bus_reset) int bus_reset() { return probes->Reset(); }
TO_PAGE(bus_write) void bus_write(std::uint32_t byte) {
    probes->WriteByte(static_cast<std::uint8_t>(byte));
}
TO_PAGE(bus_read) std::uint32_t bus_read() { return probes->ReadByte(); }
TO_PAGE(wait_ms) void wait_ms(std::uint32_t milliseconds) { probes->WaitMs(milliseconds); }

// The side is a SimulatedAir::Side.
TO_PAGE(radio_send) int radio_send(int side, std::uint32_t size) {
    cold_chain::Message message;
    if (size > message.bytes.size()) {
        return false;
    }
    std::copy_n(transfer.begin(), size, message.bytes.begin());
    message.size = size;
    return air->Send(static_cast<SimulatedAir::Side>(side), message);
}
TO_PAGE(radio_receive) std::uint32_t radio_receive(int side, std::uint32_t timeout_ms) {
    cold_chain::Message message;
    if (!air->Receive(static_cast<SimulatedAir::Side>(side), message, timeout_ms)) {
        return 0;
    }
    std::copy_n(message.bytes.begin(), message.size, transfer.begin());
    return message.size;
}
// Someone else sends a message to the gateway.
TO_PAGE(radio_intrude) void radio_intrude(std::uint32_t size) {
    cold_chain::Message message;
    message.size = std::min<std::uint32_t>(size, message.bytes.size());
    std::copy_n(transfer.begin(), message.size, message.bytes.begin());
    air->Intrude(SimulatedAir::kGateway, message);
}
TO_PAGE(set_in_reach) void set_in_reach(int in_reach) { air->SetInReach(in_reach != 0); }
TO_PAGE(now_micros) double now_micros() { return static_cast<double>(air->NowMicros()); }
TO_PAGE(set_minute) void set_minute(std::uint32_t minute) {
    const double wait = minute * kMicrosPerMinute - now_micros();
    if (wait > 0) {
        air->Advance(static_cast<std::uint64_t>(wait));
    }
}
TO_PAGE(airtime_last_hour) double airtime_last_hour(int side) {
    return static_cast<double>(air->LastHour(static_cast<SimulatedAir::Side>(side)));
}

TO_PAGE(pack_box)
void pack_box(double load_kg, double load_celsius, double ice_kg, double ice_celsius) {
    BoxSettings settings;
    settings.load_kg = load_kg;
    settings.load_celsius = load_celsius;
    settings.ice_kg = ice_kg;
    settings.ice_celsius = ice_celsius;
    box.emplace(settings);
}
TO_PAGE(box_minute) void box_minute(double outside, int lid_open) {
    box->AdvanceMinute(outside, lid_open != 0);
}
TO_PAGE(box_load) double box_load() { return box->Load(); }
TO_PAGE(box_frozen) double box_frozen() { return box->Frozen(); }

TO_PAGE(set_temperatures) void set_temperatures(double load, double air) {
    probes->SetTemperature(kLoadProbe, load);
    probes->SetTemperature(kAirProbe, air);
}
TO_PAGE(set_load_error)
void set_load_error(double at_20, double per_degree, double per_degree_squared) {
    probes->SetError(kLoadProbe, {at_20, per_degree, per_degree_squared});
}
TO_PAGE(set_load_plugged) void set_load_plugged(int plugged) {
    probes->SetPlugged(kLoadProbe, plugged != 0);
}
TO_PAGE(set_shorted) void set_shorted(int shorted) { probes->SetShorted(shorted != 0); }

}  // extern "C"
