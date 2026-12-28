// The simulated hardware of the demo: the same flash and probe simulators that the tests use.
#include <array>
#include <optional>

#include "simulated_flash.hpp"
#include "simulated_probes.hpp"
#include "test_support.hpp"

#define TO_PAGE(name) __attribute__((export_name(#name), used))

namespace {

std::optional<SimulatedFlash> flash;
std::optional<SimulatedProbes> probes;
std::array<std::uint8_t, 256> transfer{};  // the page copies flash data through here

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
