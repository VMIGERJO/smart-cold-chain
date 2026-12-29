"""The firmware in an emulated ESP32-S3, through whole trips. Runs on GitHub, not on a laptop.

The simulated parts sit around the real program: drivers, storage, watchdog and all. See
docs/firmware.md for what the emulator does not have.
"""

import os
import re
import shutil
from dataclasses import dataclass, field
from pathlib import Path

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
        # Each instruction takes 8 ns, and a chip that waits skips to the end of the wait.
        *("-icount", "shift=3,sleep=off"),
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


def test_a_short_trip() -> None:
    short = run("short", "--minutes", "5", "--do", f"1:say time {START + 60};press 2500")
    print(short.events)
    listed = short.client.get("/api/trips").json()
    assert len(listed) == 1
