#include "cold_chain/calibration_store.hpp"

#include <algorithm>

#include "device_kit/byte_order.hpp"

namespace cold_chain {
namespace {

using Bytes = std::array<std::uint8_t, kCalibrationSize>;

constexpr std::size_t kMarkerOffset = 0;
constexpr std::size_t kVersionOffset = 1;
constexpr std::size_t kTimeOffset = 4;
constexpr std::size_t kProbeOffset = 8;
constexpr std::size_t kPointsOffset = 16;
constexpr std::size_t kPointSize = 4;
constexpr std::size_t kStoredHashOffset = 32;

constexpr std::uint8_t kMarker = 0xCA;
constexpr std::uint8_t kVersion = 1;

bool IsBlank(const Bytes& bytes) {
    return std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t b) { return b == 0xFF; });
}

Bytes Encode(const Calibration& calibration) {
    Bytes bytes{};
    bytes[kMarkerOffset] = kMarker;
    bytes[kVersionOffset] = kVersion;
    PutNumber(bytes, kTimeOffset, calibration.unix_seconds);
    std::copy(calibration.probe.begin(), calibration.probe.end(), bytes.begin() + kProbeOffset);
    for (std::size_t i = 0; i < calibration.points.size(); ++i) {
        const CalibrationPoint& point = calibration.points[i];
        const std::size_t offset = kPointsOffset + i * kPointSize;
        PutNumber(bytes, offset, static_cast<std::uint16_t>(point.measured));
        PutNumber(bytes, offset + 2, static_cast<std::uint16_t>(point.reference));
    }
    return bytes;
}

Calibration Decode(const Bytes& bytes) {
    Calibration calibration;
    calibration.unix_seconds = GetNumber<std::uint32_t>(bytes, kTimeOffset);
    std::copy_n(bytes.begin() + kProbeOffset, calibration.probe.size(), calibration.probe.begin());
    for (std::size_t i = 0; i < calibration.points.size(); ++i) {
        const std::size_t offset = kPointsOffset + i * kPointSize;
        calibration.points[i] = {
            static_cast<std::int16_t>(GetNumber<std::uint16_t>(bytes, offset)),
            static_cast<std::int16_t>(GetNumber<std::uint16_t>(bytes, offset + 2))};
    }
    return calibration;
}

}  // namespace

std::size_t CalibrationStore::Slots() const {
    return std::min<std::size_t>(flash_.Size() / kCalibrationSize, UINT16_MAX);
}

StoreStatus CalibrationStore::Get(std::uint16_t number, StoredCalibration& out) {
    if (number == kNotCalibrated || number > Slots()) {
        return StoreStatus::kNotFound;
    }
    Bytes bytes{};
    if (!flash_.Read((number - std::size_t{1}) * kCalibrationSize, bytes.data(), bytes.size())) {
        return StoreStatus::kFlashError;
    }
    if (bytes[kMarkerOffset] != kMarker || bytes[kVersionOffset] != kVersion) {
        return StoreStatus::kNotFound;
    }
    Digest hash{};
    if (!sha256_(bytes.data(), kStoredHashOffset, hash)) {
        return StoreStatus::kHashError;
    }
    if (!std::equal(hash.begin(), hash.end(), bytes.begin() + kStoredHashOffset)) {
        return StoreStatus::kNotFound;
    }
    out = {number, Decode(bytes)};
    return StoreStatus::kOk;
}

StoreStatus CalibrationStore::Find(const ProbeId& probe, StoredCalibration& out) {
    StoredCalibration newest;
    for (std::size_t number = 1; number <= Slots(); ++number) {
        StoredCalibration found;
        const StoreStatus status = Get(static_cast<std::uint16_t>(number), found);
        if (status == StoreStatus::kNotFound) {
            continue;  // blank, unfinished or damaged
        }
        if (status != StoreStatus::kOk) {
            return status;
        }
        if (found.calibration.probe == probe) {
            newest = found;
        }
    }
    out = newest;
    return StoreStatus::kOk;
}

StoreStatus CalibrationStore::Add(const Calibration& calibration, std::uint16_t& number) {
    if (Check(calibration) != CalibrationStatus::kOk) {
        return StoreStatus::kRefused;
    }
    Bytes bytes = Encode(calibration);
    Digest hash{};
    if (!sha256_(bytes.data(), kStoredHashOffset, hash)) {
        return StoreStatus::kHashError;
    }
    std::copy(hash.begin(), hash.end(), bytes.begin() + kStoredHashOffset);

    // The first slot with nothing after it. A slot with an unfinished write is never used again.
    std::size_t next = 0;
    Bytes stored{};
    for (std::size_t slot = 0; slot < Slots(); ++slot) {
        if (!flash_.Read(slot * kCalibrationSize, stored.data(), stored.size())) {
            return StoreStatus::kFlashError;
        }
        if (!IsBlank(stored)) {
            next = slot + 1;
        }
    }
    if (next == Slots()) {
        return StoreStatus::kFull;
    }

    const std::size_t offset = next * kCalibrationSize;
    if (!flash_.Write(offset, bytes.data(), bytes.size()) ||
        !flash_.Read(offset, stored.data(), stored.size())) {
        return StoreStatus::kFlashError;
    }
    if (stored != bytes) {
        return StoreStatus::kNotVerified;
    }
    number = static_cast<std::uint16_t>(next + 1);
    return StoreStatus::kOk;
}

}  // namespace cold_chain
