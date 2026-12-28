#pragma once

#include <cstddef>
#include <cstdint>

#include "cold_chain/calibration.hpp"
#include "cold_chain/flash_device.hpp"
#include "cold_chain/record.hpp"

namespace cold_chain {

enum class StoreStatus {
    kOk,
    kRefused,  // failed Check
    kNotFound,
    kFull,
    kFlashError,
    kHashError,
    kNotVerified,  // did not read back as written; calling Add again is safe
};

// 64 bytes: 32 of data and 32 of hash, as in the record log.
inline constexpr std::size_t kCalibrationSize = 64;

// Every calibration this device ever had, in a flash area of its own.
//
// A new calibration is added after the old ones and never replaces them. A power cut therefore
// leaves the old one in use, and a stored temperature can always be traced to the calibration that
// corrected it. One sector holds 64.
class CalibrationStore {
public:
    // `flash` must outlive the store.
    CalibrationStore(FlashDevice& flash, Sha256 sha256) : flash_(flash), sha256_(sha256) {}

    // Checks and stores a calibration. Sets `number`, which counts from 1, when it returns kOk.
    StoreStatus Add(const Calibration& calibration, std::uint16_t& number);

    // The newest intact calibration of this probe. Returns kOk with number kNotCalibrated if there
    // is none.
    StoreStatus Find(const ProbeId& probe, StoredCalibration& out);

    // The calibration with this number.
    StoreStatus Get(std::uint16_t number, StoredCalibration& out);

private:
    std::size_t Slots() const;

    FlashDevice& flash_;
    Sha256 sha256_;
};

}  // namespace cold_chain
