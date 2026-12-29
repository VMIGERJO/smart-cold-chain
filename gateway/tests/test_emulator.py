"""The firmware in an emulated ESP32-S3, through whole trips. Runs on GitHub, not on a laptop.

The simulated parts sit around the real program: drivers, storage, watchdog and all. See
docs/firmware.md for what the emulator does not have.
"""

import os
import re
import shutil
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import pytest
from fastapi.testclient import TestClient

from cold_chain_gateway.__main__ import receive_from
from cold_chain_gateway.keys import load_or_create
from cold_chain_gateway.web import create_app

ROOT = Path(__file__).parents[2]
QEMU = os.environ.get("COLD_CHAIN_QEMU")
PICTURES = Path(os.environ.get("COLD_CHAIN_PICTURES", ROOT / "build/emulator"))
START = 1_800_000_000

pytestmark = pytest.mark.skipif(QEMU is None, reason="needs the emulator of ESP-IDF")


@dataclass
class Run:
    client: TestClient
    events: list[tuple[int, str, str]] = field(default_factory=list)

    def values(self, kind: str) -> list[tuple[int, str]]:
        return [(minute, value) for minute, name, value in self.events if name == kind]


def run(name: str, *options: str) -> Run:
    folder = PICTURES / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    flash = folder / "flash.bin"
    shutil.copy(ROOT / "firmware/emulator/build/flash.bin", flash)
    chip = [
        *(str(QEMU), "-M", "esp32s3", "-display", "none", "-monitor", "none", "-nic", "none"),
        # Each instruction takes 16 ns, a bit slower than the 80 MHz of the board. A chip that waits
        # skips to the end of the wait.
        *("-icount", "shift=4,sleep=off"),
        *("-drive", f"file={flash},if=mtd,format=raw"),
        *("-chardev", f"file,id=log,path={folder}/chip.log,append=on", "-serial", "chardev:log"),
    ]
    log = folder / "events.txt"
    database = folder / "records.db"
    bench = [str(ROOT / "build/cold_chain_bench"), "--log", str(log), "--pictures", str(folder)]
    result = receive_from([*bench, *options, "--", *chip], database)
    print((folder / "chip.log").read_text(errors="replace")[-6000:])
    flash.unlink()
    assert result == 0
    app = create_app(database, load_or_create(folder / "key.pem"), now=lambda: START + 100_000)
    events = [
        (int(match[1]), match[2], match[3])
        for match in re.finditer(r"^(\d+) (\w+) (.*)$", log.read_text(), re.MULTILINE)
    ]
    return Run(TestClient(app, base_url="http://localhost"), events)


def trips(done: Run) -> list[dict[str, Any]]:
    """The trips at the gateway, oldest first."""
    listed = done.client.get("/api/trips").json()
    found = [done.client.get(f"/api/trips/{trip['id']}").json() for trip in listed]
    return sorted(found, key=lambda trip: trip["number"])


# Pressing once skips to red cells, holding starts the trip.
START_BY_BUTTON = f"1:say time {START + 60};press 100;press 2500"


@pytest.fixture(scope="module")
def journey() -> Run:
    """Four hours with an open lid, a long time out of reach and three power cuts."""
    return run(
        "journey",
        *("--minutes", "240", "--profile", "2", "--do", START_BY_BUTTON),
        *("--lid-open", "60-130", "--out-of-reach", "80-150", "--do", "100:press 100"),
        *("--power-off", "170-180", "--power-off", "200-201", "--power-off", "215-216"),
        *("--battery-low", "225-241", "--do", "239:say status"),
    )


def test_cc02_limits_are_chosen_with_the_button(journey: Run) -> None:
    [trip] = trips(journey)
    assert (trip["profile"], trip["low"], trip["high"]) == ("red_cells", 200, 600)
    assert trip["simulated"] is True
    shown = [value for minute, value in journey.values("shows") if minute <= 1]
    assert any("COLD STORAGE" in value for value in shown)
    assert "RED CELLS" in " ".join(shown)


def test_cc05_every_reading_arrives(journey: Run) -> None:
    [trip] = trips(journey)
    assert trip["summary"]["missing_records"] == 0
    # The trip starts after the first minute. During a power cut nothing is measured, and the
    # reading of the minute in which the power fails may or may not have been stored.
    power_was_off = 10 + 1 + 1
    records = trip["summary"]["records"]
    assert 239 - power_was_off <= records <= 239 - power_was_off + 3
    status = journey.values("said")[-1][1]
    assert " damaged 0 " in status
    assert "clock set" in status
    assert "radio paired" in status


def test_cc05_the_logger_was_paired_over_its_cable(journey: Run) -> None:
    minute, reply = journey.values("said")[0]
    assert minute == 1
    assert re.fullmatch(r"ok key [0-9a-f]{8}", reply)


def test_cc06_the_opening_of_the_lid_is_in_the_records(journey: Run) -> None:
    [trip] = trips(journey)
    [opening] = trip["summary"]["lid_openings"]
    assert abs(opening["from"] - (START + 59 * 60)) < 120
    assert abs(opening["to"] - (START + 130 * 60)) < 120


def test_cc04_a_low_battery_is_in_the_records(journey: Run) -> None:
    [trip] = trips(journey)
    summary = trip["summary"]
    assert summary["battery_millivolts"] == 4200
    assert abs(summary["battery_low_since"] - (START + 227 * 60)) < 120
    # The alarm is on, and that matters more.
    assert not any("LOW BATTERY" in value for _, value in journey.values("shows"))


def test_cc06_the_time_is_right_after_a_power_cut(journey: Run) -> None:
    [trip] = trips(journey)
    times = [time for time, _, _ in trip["readings"]]
    assert times == sorted(times)
    # The last reading comes after the gateway told the time again.
    assert abs(times[-1] - (START + 240 * 60)) < 120


def test_cc08_cc10_the_alarm_sounds_until_someone_presses(journey: Run) -> None:
    [trip] = trips(journey)
    [alarm] = trip["summary"]["alarms"]
    assert alarm["kind"] == "too_warm"
    first = next(time for time, load, _ in trip["readings"] if load > 600)
    assert alarm["from"] == first
    pins = journey.values("pins")
    sounding = [minute for minute, value in pins if value == "11"]
    silent = [minute for minute, value in pins if value == "01"]
    assert sounding
    # Buzzer and light go on and off about once a second.
    assert len(sounding) > 60
    assert min(sounding) < 100
    assert max(minute for minute in sounding if minute < 170) == 100
    assert min(silent) == 100
    assert any("TOO WARM" in value for _, value in journey.values("shows"))


def test_a_signed_report_comes_out(journey: Run) -> None:
    [trip] = trips(journey)
    answer = journey.client.post(f"/api/trips/{trip['id']}/report")
    checked = journey.client.post("/api/check", content=answer.text).json()
    assert checked["valid"] is True
    assert checked["trip"] == trip


def test_cc05_every_start_was_expected(journey: Run) -> None:
    power_on = "1"
    assert [reason for _, reason in journey.values("boot")] == [power_on] * 4


def test_cc08_a_hanging_model_costs_one_restart() -> None:
    done = run(
        "hanging-model",
        *("--minutes", "40", "--profile", "2", "--do", START_BY_BUTTON),
        *("--lid-open", "2-40", "--hang", "30", "--do", "39:say status"),
    )
    [first, second] = done.values("boot")
    assert first == (0, "1")
    assert second[0] == 30
    assert second[1] in ("6", "7")  # the watchdog for tasks, or that for interrupts
    [trip] = trips(done)
    # Nothing is lost: the reading was stored and sent before the model started.
    assert trip["summary"]["records"] == 39
    assert trip["summary"]["missing_records"] == 0
    # The alarm was on, and its sound went on during the hang.
    assert trip["summary"]["alarms"][0]["kind"] == "too_warm"
    during = [value for minute, value in done.values("pins") if minute == 30]
    assert len([value for value in during if value == "11"]) >= 30  # once a second
    assert "forecast off" in done.values("said")[-1][1]


def test_cc05_survives_power_cuts_at_any_moment() -> None:
    cuts = [option for i in range(5, 65, 3) for option in ("--power-off", f"{i}-{i + 1}")]
    done = run(
        "power-cuts",
        # Every restart begins without saved airtime, so sending catches up only after the last cut.
        *("--minutes", "100", "--do", f"1:say time {START + 60};press 2500", *cuts),
        *("--battery-low", "80-90", "--do", "99:say status"),
    )
    assert len(done.values("boot")) == 21
    # CC-04: the third low reading in a row warns, and new cells end it.
    battery = [(minute, "LOW BATTERY" in value) for minute, value in done.values("shows")]
    low = [minute for minute, is_low in battery if is_low]
    assert min(low) == 82
    assert max(low) < 90
    assert (90, False) in battery
    [trip] = trips(done)
    assert trip["summary"]["missing_records"] == 0
    assert 99 - 20 <= trip["summary"]["records"] <= 99
    assert " damaged 0 " in done.values("said")[-1][1]
