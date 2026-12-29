"""Makes trips as the device does, written apart from the code under test. All data is invented."""

import hashlib
import struct
from dataclasses import dataclass, field

START = 1_800_000_000
DEVICE = 0xDE300000000001


def trip_bytes(
    number: int = 1, low: int = 200, high: int = 800, profile: int = 1, flags: int = 3
) -> bytes:
    fields = (0x7C, 1, flags, profile, number, START, DEVICE, low, high, 60)
    return struct.pack("<BBBBIIQhhH", *fields) + bytes(6)


@dataclass
class TripBuilder:
    trip: bytes = field(default_factory=trip_bytes)
    records: list[bytes] = field(default_factory=list)
    gaps: dict[int, bytes] = field(default_factory=dict)
    sequence: int = 0
    last: bytes = b""

    def __post_init__(self) -> None:
        self.last = hashlib.sha256(self.trip).digest()

    def add(
        self,
        load: int = 500,
        *,
        status: int = 0,
        alarm: int = 0,
        minute: int | None = None,
        calibration: int = 1,
        device: int = DEVICE,
        flags: int = 3,  # the clock was set and the lid was closed
        battery: int = 206,
        version: int = 4,
    ) -> bytes:
        time = START + 60 * (self.sequence + 1 if minute is None else minute)
        data = struct.pack(
            "<BBBBIIQhBBhBBHH",
            *(0xCC, version, flags, alarm, self.sequence, time, device),
            *(load, status, battery, 2100, 0, 0, calibration, 0),
        )
        record = data + hashlib.sha256(self.last + data).digest()
        self.records.append(record)
        self.last = record[-32:]
        self.sequence += 1
        return record

    def lose_last(self) -> None:
        """The last record was damaged in the device, and never arrives."""
        self.records.pop()
        self.gaps[self.sequence] = self.last


def example() -> TripBuilder:
    """Ten records: warm from the fourth to the sixth, and one missing."""
    trip = TripBuilder()
    for load, alarm in ((500, 0), (600, 0), (700, 0), (850, 2), (900, 2), (790, 2), (700, 0)):
        trip.add(load, alarm=alarm)
    trip.add()
    trip.lose_last()
    trip.add(650)
    trip.add(0, status=1)
    trip.add(600)
    return trip
