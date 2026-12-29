"""A whole trip: simulated box, C++ device and gateway board, then this program. No hardware."""

import json
import os
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

from cold_chain_gateway.__main__ import receive_from
from cold_chain_gateway.keys import load_or_create
from cold_chain_gateway.web import create_app

ROOT = Path(__file__).parents[2]
SIMULATION = Path(os.environ.get("COLD_CHAIN_TRIP", ROOT / "build/cold_chain_trip"))
MINUTES = 420
# The lid is open long enough for an alarm, and the power and the radio both fail.
EVENTS = ("--lid-open", "120-200", "--out-of-reach", "150-215", "--power-off", "260-280")
BATTERY = ("--battery-low", "400-421")


@dataclass
class Gateway:
    folder: Path
    client: TestClient

    def report(self, trip_id: str) -> str:
        response = self.client.post(f"/api/trips/{trip_id}/report")
        assert response.status_code == 200
        return response.text


@pytest.fixture(scope="module")
def gateway(tmp_path_factory: pytest.TempPathFactory) -> Gateway:
    folder = tmp_path_factory.mktemp("gateway")
    database = folder / "records.db"
    command = [str(SIMULATION), "--minutes", str(MINUTES), *EVENTS, *BATTERY]
    assert receive_from(command, database) == 0
    # The next trip of the same device, after its log was erased.
    second = ["--trip-number", "2", "--minutes", "30", "--profile", "3"]
    warm = ["--load", "22", "--ice", "22"]
    assert receive_from([str(SIMULATION), *second, *warm], database) == 0
    key = load_or_create(folder / "key.pem")
    app = create_app(database, key, now=lambda: 1_800_100_000)
    return Gateway(folder, TestClient(app, base_url="http://localhost"))


def test_demo01_the_dashboard_shows_the_whole_trip(gateway: Gateway) -> None:
    listed = gateway.client.get("/api/trips").json()
    assert sorted(trip["number"] for trip in listed) == [1, 2]
    first = next(trip["id"] for trip in listed if trip["number"] == 1)
    trip = gateway.client.get(f"/api/trips/{first}").json()
    summary = trip["summary"]
    assert trip["simulated"] is True
    # CC-05: only the minutes without power are missing.
    assert summary["records"] == len(trip["readings"]) == MINUTES - 20
    assert summary["missing_records"] == 0
    start = trip["started"]
    assert summary["silences"] == [{"from": start + 259 * 60, "to": start + 280 * 60}]
    # CC-08: the alarm started with the first reading above the limit.
    alarm = summary["alarms"][0]
    first_warm = next(time for time, load, _ in trip["readings"] if load > 800)
    assert (alarm["kind"], alarm["from"]) == ("too_warm", first_warm)
    # CC-06: the opening of the lid is in the records. It counts from the reading before it.
    assert summary["lid_openings"] == [{"from": start + 119 * 60, "to": start + 199 * 60}]
    # CC-04: three low readings make a warning.
    assert summary["battery_low_since"] == start + 402 * 60
    assert summary["battery_millivolts"] == 4200


def test_cc02_the_second_trip_has_its_own_limits(gateway: Gateway) -> None:
    listed = gateway.client.get("/api/trips").json()
    second = next(trip["id"] for trip in listed if trip["number"] == 2)
    trip = gateway.client.get(f"/api/trips/{second}").json()
    assert (trip["profile"], trip["low"], trip["high"]) == ("platelets", 2000, 2400)
    assert trip["summary"]["alarms"] == []
    assert trip["summary"]["records"] == 30


def test_a_report_can_be_checked_by_dashboard_and_command(gateway: Gateway) -> None:
    trip_id = gateway.client.get("/api/trips").json()[0]["id"]
    text = gateway.report(trip_id)
    checked = gateway.client.post("/api/check", content=text).json()
    assert checked["valid"] is True
    assert checked["trip"] == gateway.client.get(f"/api/trips/{trip_id}").json()

    changed = json.loads(text)
    changed["payload"] = changed["payload"][:-20] + "A" * 20
    answer = gateway.client.post("/api/check", content=json.dumps(changed)).json()
    assert answer["valid"] is False
    assert "signature" in answer["reason"]

    key = gateway.client.get("/api/key").json()["public_key"]
    for content, code, words in (
        (text, 0, "SIMULATED"),
        (json.dumps(changed), 1, "NOT VALID"),
    ):
        path = gateway.folder / "report.json"
        path.write_text(content)
        command = [sys.executable, "-m", "cold_chain_gateway", "check", str(path), "--key", key]
        result = subprocess.run(
            command, capture_output=True, text=True, check=False, cwd=ROOT / "gateway"
        )
        assert result.returncode == code
        assert words in result.stdout


def test_an_export_is_noted(gateway: Gateway) -> None:
    from cold_chain_gateway.store import open_store

    trip_id = gateway.client.get("/api/trips").json()[-1]["id"]
    with open_store(gateway.folder / "records.db") as store:
        before = len(store.exports(trip_id))
        gateway.report(trip_id)
        made_at, records, _ = store.exports(trip_id)[-1]
        assert len(store.exports(trip_id)) == before + 1
        assert (made_at, records) == (1_800_100_000, len(store.load(trip_id).records))


def test_only_this_computer_can_ask(gateway: Gateway) -> None:
    assert gateway.client.get("/api/trips", headers={"host": "example.org"}).status_code == 400
    assert gateway.client.get("/api/trips/00").status_code == 404
    assert gateway.client.post("/api/trips/zz/report").status_code == 404


def test_the_key_is_private_and_stays_the_same(tmp_path: Path) -> None:
    path = tmp_path / "key.pem"
    key = load_or_create(path)
    assert path.stat().st_mode & 0o777 == 0o600
    assert load_or_create(path).public == key.public
    path.write_text("not a key")
    with pytest.raises(ValueError, match=r".+"):
        load_or_create(path)
