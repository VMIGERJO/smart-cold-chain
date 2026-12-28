"""What a person wants to know about a trip. It counts and lists, and judges nothing."""

import itertools
import math
from collections.abc import Sequence
from typing import Any

from cold_chain_gateway.records import Alarm, Record, Trip

# The value that is commonly used for medicines, in kJ/mol. Divided by the gas constant it is
# 10,000 K.
ACTIVATION_ENERGY = 83.144
GAS_CONSTANT = 0.0083144
_ZERO_CELSIUS = 273.15


def mean_kinetic_temperature(temperatures: Sequence[int]) -> int | None:
    """One temperature with the same effect on a medicine as the whole trip, in hundredths.

    Warm periods count for more than in an average. Information only: it never ends an alarm.
    """
    if not temperatures:
        return None
    factor = ACTIVATION_ENERGY / GAS_CONSTANT
    effect = math.fsum(math.exp(-factor / (t / 100 + _ZERO_CELSIUS)) for t in temperatures)
    kelvin = factor / -math.log(effect / len(temperatures))
    return round((kelvin - _ZERO_CELSIUS) * 100)


def _alarms(records: Sequence[Record]) -> list[dict[str, Any]]:
    alarms: list[dict[str, Any]] = []
    current = Alarm.NONE
    for record in records:
        if record.alarm == current:
            continue
        if current != Alarm.NONE:
            alarms[-1]["to"] = record.unix_seconds
        if record.alarm != Alarm.NONE:
            alarms.append(
                {"kind": record.alarm.name.lower(), "from": record.unix_seconds, "to": None}
            )
        current = record.alarm
    return alarms


def _silences(trip: Trip, records: Sequence[Record]) -> list[dict[str, int]]:
    """Periods in which at least one reading should have come but did not."""
    times = [trip.unix_seconds, *(record.unix_seconds for record in records)]
    return [
        {"from": before, "to": after}
        for before, after in itertools.pairwise(times)
        if after - before > 1.5 * trip.interval_seconds
    ]


def summarise(trip: Trip, records: Sequence[Record]) -> dict[str, Any]:
    loads = [record.load for record in records if record.load is not None]
    return {
        "records": len(records),
        "missing_records": records[-1].sequence + 1 - len(records) if records else 0,
        "first": records[0].unix_seconds if records else None,
        "last": records[-1].unix_seconds if records else None,
        "clock_was_set": trip.clock_was_set and all(record.clock_was_set for record in records),
        "lowest": min(loads, default=None),
        "highest": max(loads, default=None),
        "readings_too_cold": sum(load < trip.low for load in loads),
        "readings_too_warm": sum(load > trip.high for load in loads),
        "readings_failed": len(records) - len(loads),
        "readings_not_calibrated": sum(
            record.load is not None and record.load_calibration == 0 for record in records
        ),
        "mean_kinetic_temperature": mean_kinetic_temperature(loads),
        "alarms": _alarms(records),
        "silences": _silences(trip, records),
    }


def view(trip_id: str, trip: Trip, records: Sequence[Record]) -> dict[str, Any]:
    """Everything that the dashboard shows of one trip."""
    return {
        "id": trip_id,
        "number": trip.number,
        "device": f"{trip.device_id:016X}",
        "profile": trip.profile.name.lower(),
        "low": trip.low,
        "high": trip.high,
        "started": trip.unix_seconds,
        "simulated": trip.simulated,
        "interval": trip.interval_seconds,
        "summary": summarise(trip, records),
        "readings": [[r.unix_seconds, r.load, r.air] for r in records],
    }
