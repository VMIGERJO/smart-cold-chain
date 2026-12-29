import pytest

from cold_chain_gateway.records import read_chain
from cold_chain_gateway.summary import mean_kinetic_temperature, summarise, view
from tests.build import START, TripBuilder, example


def summary_of(trip: TripBuilder) -> dict:
    return summarise(*read_chain(trip.trip, trip.records, trip.gaps))


def test_counts_what_happened() -> None:
    summary = summary_of(example())
    assert summary == {
        "records": 10,
        "missing_records": 1,
        "first": START + 60,
        "last": START + 11 * 60,
        "clock_was_set": True,
        "lowest": 500,
        "highest": 900,
        "readings_too_cold": 0,
        "readings_too_warm": 2,
        "readings_failed": 1,
        "readings_not_calibrated": 0,
        "mean_kinetic_temperature": summary["mean_kinetic_temperature"],
        "alarms": [{"kind": "too_warm", "from": START + 4 * 60, "to": START + 7 * 60}],
        "silences": [{"from": START + 7 * 60, "to": START + 9 * 60}],
        "lid_openings": [],
        "battery_millivolts": 5150,
        "battery_low_since": None,
    }


def test_cc06_lists_when_the_lid_was_open() -> None:
    trip = TripBuilder()
    for flags in (5, 3, 3, 5, 5, 3):  # 5: opened since the reading before
        trip.add(flags=flags)
    assert summary_of(trip)["lid_openings"] == [
        {"from": START, "to": START + 60},
        {"from": START + 3 * 60, "to": START + 5 * 60},
    ]


def test_cc04_says_since_when_the_battery_is_low() -> None:
    trip = TripBuilder()
    for flags, battery in ((3, 206), (11, 170), (3, 214), (11, 172), (11, 0)):
        trip.add(flags=flags, battery=battery)
    summary = summary_of(trip)
    assert summary["battery_low_since"] == START + 4 * 60
    assert summary["battery_millivolts"] is None


def test_cc05_a_trip_of_older_firmware_keeps_its_summary() -> None:
    trip = TripBuilder()
    trip.add(version=3, flags=1, battery=0)
    assert "lid_openings" not in summary_of(trip)
    trip.add()  # the logger got new firmware on the way
    assert summary_of(trip)["battery_millivolts"] == 5150


def test_an_alarm_that_is_still_on_has_no_end() -> None:
    trip = TripBuilder()
    trip.add(900, alarm=2)
    trip.add(100, alarm=1)
    assert summary_of(trip)["alarms"] == [
        {"kind": "too_warm", "from": START + 60, "to": START + 120},
        {"kind": "too_cold", "from": START + 120, "to": None},
    ]


def test_a_period_without_power_is_a_silence() -> None:
    trip = TripBuilder()
    trip.add(minute=1)
    trip.add(minute=2)
    trip.add(minute=40)
    assert summary_of(trip)["silences"] == [{"from": START + 120, "to": START + 2400}]


def test_a_trip_without_records_or_temperatures() -> None:
    trip = TripBuilder()
    assert summary_of(trip)["records"] == 0
    assert summary_of(trip)["mean_kinetic_temperature"] is None
    trip.add(0, status=2, calibration=0)
    summary = summary_of(trip)
    assert (summary["lowest"], summary["highest"]) == (None, None)
    assert (summary["readings_failed"], summary["readings_not_calibrated"]) == (1, 0)


def test_says_when_a_clock_was_not_set() -> None:
    trip = TripBuilder()
    trip.add()
    trip.add(flags=0)
    assert summary_of(trip)["clock_was_set"] is False


def test_mean_kinetic_temperature_of_a_steady_load_is_that_temperature() -> None:
    for celsius in (-1000, 0, 500, 2500):
        assert mean_kinetic_temperature([celsius] * 100) == celsius


def test_mean_kinetic_temperature_matches_a_calculation_by_hand() -> None:
    # Half the time at 5 °C and half at 25 °C, with 10,000 K:
    # exp(-35.952) = 2.434e-16 and exp(-33.540) = 2.714e-15, so the mean is 1.479e-15.
    # 10000 / -ln(1.479e-15) = 292.85 K = 19.70 °C. The average would be 15 °C.
    assert mean_kinetic_temperature([500, 2500]) == pytest.approx(1970, abs=2)


def test_the_view_says_that_a_trip_is_simulated() -> None:
    trip = example()
    shown = view("ab", *read_chain(trip.trip, trip.records, trip.gaps))
    assert shown["simulated"] is True
    assert (shown["profile"], shown["low"], shown["high"]) == ("cold", 200, 800)
    assert shown["readings"][0] == [START + 60, 500, 2100]
    assert shown["readings"][8] == [START + 600, None, 2100]


def test_cc02_the_limits_themselves_are_allowed() -> None:
    trip = TripBuilder()
    for load in (199, 200, 800, 801):
        trip.add(load)
    summary = summary_of(trip)
    assert (summary["readings_too_cold"], summary["readings_too_warm"]) == (1, 1)
