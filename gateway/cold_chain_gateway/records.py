"""Reads trips and records in the byte layout of the device, and checks their chain of hashes.

The layouts are in docs/record-log.md and docs/trips.md. This is written apart from the C++ code, so
the two check each other.
"""

import hashlib
import struct
from collections.abc import Iterable, Mapping
from dataclasses import dataclass
from enum import IntEnum

TRIP_SIZE = 32
RECORD_SIZE = 64
HASH_SIZE = 32

_TRIP = struct.Struct("<BBBBIIQhhH6x")
_RECORD = struct.Struct("<BBBBIIQhBBhBxHH")
_CLOCK_WAS_SET = 1
_LID_SHIFT = 1
_LID_MASK = 3
_BATTERY_IS_LOW = 8
_BATTERY_STEP_MILLIVOLTS = 25
_SIMULATED = 2


class BadDataError(Exception):
    """The bytes are not what the device would have made."""


class Profile(IntEnum):
    COLD = 1
    RED_CELLS = 2
    PLATELETS = 3


class SensorStatus(IntEnum):
    OK = 0
    MISSING = 1
    OUT_OF_RANGE = 2
    CHECKSUM_ERROR = 3
    NOT_MEASURED = 4


class Alarm(IntEnum):
    NONE = 0
    TOO_COLD = 1
    TOO_WARM = 2
    NO_READING = 3


class Lid(IntEnum):
    UNKNOWN = 0
    CLOSED = 1
    OPENED = 2  # at some moment since the record before


@dataclass(frozen=True)
class Trip:
    number: int
    unix_seconds: int
    clock_was_set: bool
    simulated: bool
    device_id: int
    profile: Profile
    low: int  # hundredths of a degree Celsius, as all temperatures here
    high: int
    interval_seconds: int


@dataclass(frozen=True)
class Record:
    sequence: int
    unix_seconds: int
    clock_was_set: bool
    device_id: int
    load: int | None  # None if the probe gave no temperature
    load_status: SensorStatus
    load_calibration: int
    air: int | None
    air_status: SensorStatus
    air_calibration: int
    alarm: Alarm
    # Since version 4 of the layout. Older records know nothing about these.
    lid: Lid | None
    battery_millivolts: int | None
    battery_is_low: bool


def hash_trip(data: bytes) -> bytes:
    """The hash that the first record of the trip is linked to."""
    return hashlib.sha256(data).digest()


def stored_hash(data: bytes) -> bytes:
    """The hash inside a record, without checking it."""
    return data[-HASH_SIZE:]


def decode_trip(data: bytes) -> Trip:
    if len(data) != TRIP_SIZE:
        raise BadDataError("a trip has 32 bytes")
    marker, version, flags, profile, number, seconds, device, low, high, interval = _TRIP.unpack(
        data
    )
    if marker != 0x7C or version != 1 or profile not in set(Profile):
        raise BadDataError("this is not a trip of a known version and profile")
    if number == 0 or low >= high or interval == 0:
        raise BadDataError("the trip has impossible values")
    return Trip(
        number=number,
        unix_seconds=seconds,
        clock_was_set=bool(flags & _CLOCK_WAS_SET),
        simulated=bool(flags & _SIMULATED),
        device_id=device,
        profile=Profile(profile),
        low=low,
        high=high,
        interval_seconds=interval,
    )


def decode_record(data: bytes) -> Record:
    """Reads the fields. Does not check the hash."""
    if len(data) != RECORD_SIZE:
        raise BadDataError("a record has 64 bytes")
    (
        marker,
        version,
        flags,
        alarm,
        sequence,
        seconds,
        device,
        load,
        load_status,
        battery,
        air,
        air_status,
        load_calibration,
        air_calibration,
    ) = _RECORD.unpack(data[:-HASH_SIZE])
    if marker != 0xCC or version not in (3, 4):
        raise BadDataError("this is not a record of a known version")
    if max(load_status, air_status) > max(SensorStatus) or alarm > max(Alarm):
        raise BadDataError("the record has a status that does not exist")
    lid = flags >> _LID_SHIFT & _LID_MASK
    if lid > max(Lid):
        raise BadDataError("the record has a lid that is impossible")
    new = version >= 4
    return Record(
        sequence=sequence,
        unix_seconds=seconds,
        clock_was_set=bool(flags & _CLOCK_WAS_SET),
        device_id=device,
        load=load if load_status == SensorStatus.OK else None,
        load_status=SensorStatus(load_status),
        load_calibration=load_calibration,
        air=air if air_status == SensorStatus.OK else None,
        air_status=SensorStatus(air_status),
        air_calibration=air_calibration,
        alarm=Alarm(alarm),
        lid=Lid(lid) if new else None,
        battery_millivolts=battery * _BATTERY_STEP_MILLIVOLTS if new and battery else None,
        battery_is_low=new and bool(flags & _BATTERY_IS_LOW),
    )


def check_link(data: bytes, previous: bytes) -> None:
    """Checks that this record was made right after the one with the hash `previous`."""
    if hashlib.sha256(previous + data[:-HASH_SIZE]).digest() != stored_hash(data):
        raise BadDataError("the hash of a record does not match its contents")


class Chain:
    """Accepts the records of one trip in order.

    A record that was damaged in the device never arrives. The next one is then linked to a hash
    that nobody else has, so that hash is given along with it.
    """

    def __init__(self, trip_data: bytes) -> None:
        self.trip = decode_trip(trip_data)
        self.next_sequence = 0
        self.last_hash = hash_trip(trip_data)

    def add(self, data: bytes, previous: bytes) -> Record:
        record = decode_record(data)
        if record.device_id != self.trip.device_id:
            raise BadDataError("the record is from another device")
        if record.sequence < self.next_sequence:
            raise BadDataError("the records are not in order")
        if (record.sequence == self.next_sequence) != (previous == self.last_hash):
            raise BadDataError("the record is not linked to the one before it")
        check_link(data, previous)
        self.next_sequence = record.sequence + 1
        self.last_hash = stored_hash(data)
        return record


def read_chain(
    trip_data: bytes, records: Iterable[bytes], gaps: Mapping[int, bytes]
) -> tuple[Trip, list[Record]]:
    """Checks a whole trip. `gaps` has the previous hash of each record that comes after a gap."""
    chain = Chain(trip_data)
    unused = dict(gaps)
    decoded = []
    for data in records:
        sequence = decode_record(data).sequence
        decoded.append(chain.add(data, unused.pop(sequence, chain.last_hash)))
    if unused:
        raise BadDataError("a gap is listed that is not there")
    return chain.trip, decoded
