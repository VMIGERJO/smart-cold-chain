from dataclasses import replace

import pytest

from cold_chain_gateway.records import (
    Alarm,
    BadDataError,
    Lid,
    Profile,
    SensorStatus,
    decode_record,
    decode_trip,
    read_chain,
)
from tests.build import DEVICE, START, TripBuilder, example, trip_bytes

# The same bytes as in tests/record_test.cpp and tests/trip_test.cpp, which the C++ code makes.
CPP_RECORD = bytes.fromhex("cc040d0104030201068d326b010000000030de00fffb00c30000030003020000")
CPP_RECORD_3 = bytes.fromhex("cc03010104030201068d326b010000000030de00fffb00000000030003020000")
CPP_TRIP = bytes.fromhex("7c01030204030201068d326b010000000030de006aff58022c01000000000000")


def test_cc06_reads_the_record_layout_of_the_device() -> None:
    record = decode_record(CPP_RECORD + bytes(32))
    assert record.sequence == 0x01020304
    assert record.unix_seconds == 0x6B328D06
    assert record.clock_was_set
    assert record.device_id == DEVICE
    assert (record.load, record.load_status, record.load_calibration) == (-1025, 0, 0x0203)
    assert (record.air, record.air_status) == (None, SensorStatus.CHECKSUM_ERROR)
    assert record.alarm == Alarm.TOO_COLD
    assert (record.lid, record.battery_millivolts, record.battery_is_low) == (
        Lid.OPENED,
        4875,
        True,
    )


def test_cc05_still_reads_version_3() -> None:
    new = decode_record(CPP_RECORD + bytes(32))
    old = decode_record(CPP_RECORD_3 + bytes(32))
    assert (old.lid, old.battery_millivolts, old.battery_is_low) == (None, None, False)
    assert replace(old, lid=new.lid, battery_millivolts=4875, battery_is_low=True) == new


def test_cc06_reads_the_trip_layout_of_the_device() -> None:
    trip = decode_trip(CPP_TRIP)
    assert (trip.number, trip.unix_seconds, trip.device_id) == (0x01020304, 0x6B328D06, DEVICE)
    assert (trip.profile, trip.low, trip.high) == (Profile.RED_CELLS, -150, 600)
    assert trip.interval_seconds == 300
    assert trip.simulated
    assert trip.clock_was_set
    assert not decode_trip(trip_bytes(flags=0)).simulated


@pytest.mark.parametrize(
    "data",
    [
        b"",
        trip_bytes()[:-1],
        b"\x00" + trip_bytes()[1:],
        trip_bytes(profile=4),
        trip_bytes(0),
        trip_bytes(low=800, high=200),
    ],
)
def test_refuses_what_is_not_a_trip(data: bytes) -> None:
    with pytest.raises(BadDataError):
        decode_trip(data)


@pytest.mark.parametrize(
    ("offset", "value"), [(0, 0), (1, 2), (1, 5), (2, 7), (3, 4), (22, 5), (26, 5)]
)
def test_refuses_what_is_not_a_record(offset: int, value: int) -> None:
    data = bytearray(TripBuilder().add())
    data[offset] = value
    with pytest.raises(BadDataError):
        decode_record(bytes(data))


def test_cc05_accepts_a_whole_trip_with_a_visible_gap() -> None:
    trip = example()
    decoded, records = read_chain(trip.trip, trip.records, trip.gaps)
    assert decoded.number == 1
    assert [record.sequence for record in records] == [0, 1, 2, 3, 4, 5, 6, 8, 9, 10]
    assert records[0].unix_seconds == START + 60


def test_cc05_notices_every_changed_bit() -> None:
    trip = example()
    for bit in range(64 * 8):
        changed = bytearray(trip.records[4])
        changed[bit // 8] ^= 1 << bit % 8
        records = [*trip.records[:4], bytes(changed), *trip.records[5:]]
        with pytest.raises(BadDataError):
            read_chain(trip.trip, records, trip.gaps)


def test_cc05_notices_missing_swapped_and_foreign_records() -> None:
    trip = example()
    good = trip.records
    swapped = [good[1], good[0], *good[2:]]
    for records in (good[1:], good[:3] + good[4:], swapped, [*good, good[-1]]):
        with pytest.raises(BadDataError):
            read_chain(trip.trip, records, trip.gaps)
    with pytest.raises(BadDataError):
        read_chain(trip.trip, good, {**trip.gaps, 3: bytes(32)})
    with pytest.raises(BadDataError, match="gap"):
        read_chain(trip.trip, good, {**trip.gaps, 7: bytes(32)})
    with pytest.raises(BadDataError):
        read_chain(trip.trip, good, {})
    with pytest.raises(BadDataError):
        read_chain(trip_bytes(number=2), good, trip.gaps)
    foreign = TripBuilder()
    foreign.add(device=DEVICE + 1)
    with pytest.raises(BadDataError, match="another device"):
        read_chain(foreign.trip, foreign.records, {})


def test_cc05_a_changed_limit_breaks_the_chain() -> None:
    trip = example()
    with pytest.raises(BadDataError):
        read_chain(trip_bytes(high=900), trip.records, trip.gaps)


def test_cc05_a_record_after_a_gap_says_so() -> None:
    # A number is skipped, but the record is linked as if nothing is missing.
    skipped = TripBuilder()
    skipped.add()
    skipped.sequence += 1
    skipped.add()
    # A record was replaced, and the next one is linked to the original.
    replaced = TripBuilder()
    replaced.add()
    replaced.last = bytes(32)
    replaced.add()
    replaced.gaps[1] = bytes(32)
    for trip in (skipped, replaced):
        with pytest.raises(BadDataError, match="not linked"):
            read_chain(trip.trip, trip.records, trip.gaps)
