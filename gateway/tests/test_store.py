import contextlib
import hashlib
import os
import select
import sqlite3
import termios
import threading
import time
from pathlib import Path

import pytest

from cold_chain_gateway.link import Link, serve, serve_port
from cold_chain_gateway.records import BadDataError
from cold_chain_gateway.store import Store, open_store
from tests.build import TripBuilder, example, trip_bytes


def lines_for(trip: TripBuilder) -> list[str]:
    """What the board sends for a whole trip."""
    previous = hashlib.sha256(trip.trip).digest()
    lines = [f"trip {trip.trip.hex()}"]
    for record in trip.records:
        sequence = int.from_bytes(record[4:8], "little")
        lines.append(f"record {record.hex()} {trip.gaps.get(sequence, previous).hex()}")
        previous = record[-32:]
    return lines


@pytest.fixture
def path(tmp_path: Path) -> Path:
    return tmp_path / "records.db"


def test_cc05_stores_a_trip_as_it_came(path: Path) -> None:
    trip = example()
    link = Link(Store(path))
    answers = [link.answer(line) for line in lines_for(trip)]
    trip_hash = hashlib.sha256(trip.trip).hexdigest()
    assert answers[0] == f"at {trip_hash} 0 {trip_hash}"
    assert answers[1] == f"saved {trip.records[0][-32:].hex()}"

    stored = Store(path).load(trip_hash)
    assert (stored.data, stored.records, stored.gaps) == (trip.trip, trip.records, trip.gaps)
    assert stored.id == trip_hash


def test_cc05_continues_after_a_restart(path: Path) -> None:
    trip = example()
    lines = lines_for(trip)
    first = Link(Store(path))
    for line in lines[:5]:
        first.answer(line)
    second = Link(Store(path))
    with pytest.raises(BadDataError):
        second.answer(lines[5])  # no trip is open yet
    assert second.answer(lines[0]).endswith(f" 4 {trip.records[3][-32:].hex()}")
    for line in lines[5:]:
        second.answer(line)
    trip_id = Store(path).trip_ids()[0]
    assert Store(path).load(trip_id).records == trip.records


def test_cc05_never_confirms_a_wrong_record(path: Path) -> None:
    trip = example()
    lines = lines_for(trip)
    answers: list[str] = []
    wrong = lines[2].replace("cc04", "cc02", 1)
    damaged = lines[2][:30] + ("0" if lines[2][30] != "0" else "1") + lines[2][31:]
    sent = [lines[0], lines[1], lines[1], wrong, damaged, "", "hello", lines[2]]
    serve((f"{line}\n" for line in sent), answers.append, Store(path))
    assert [answer.split()[0] for answer in answers] == [
        *("at", "saved", "no", "no", "no", "no", "no", "saved")
    ]


def test_cc06_tells_the_time(path: Path) -> None:
    assert Link(Store(path), now=lambda: 1_900_000_000.9).answer("time") == "time 1900000000"


def test_cc05_talks_to_a_board_on_a_cable(path: Path) -> None:
    trip = example()
    board, port = os.openpty()
    name = Path(os.ttyname(port))

    def answers() -> None:
        with contextlib.suppress(OSError), open_store(path) as store:
            serve_port(name, store)

    computer = threading.Thread(target=answers, daemon=True)
    computer.start()
    deadline = time.monotonic() + 5
    while termios.tcgetattr(port)[3] & termios.ICANON:  # the computer has not opened it yet
        assert time.monotonic() < deadline
        time.sleep(0.01)
    received = []
    for line in lines_for(trip):
        os.write(board, line.encode() + b"\n")
        answer = b""
        while not answer.endswith(b"\n"):
            assert select.select([board], [], [], 5)[0], "no answer"
            answer += os.read(board, 4096)
        received.append(answer.decode())
    os.close(port)
    os.close(board)  # the cable is pulled out
    computer.join(timeout=5)
    assert not computer.is_alive()
    assert received[0].startswith("at ")
    assert received[1:] == [f"saved {record[-32:].hex()}\n" for record in trip.records]
    assert Store(path).load(Store(path).trip_ids()[0]).records == trip.records


def test_cc05_keeps_two_trips_apart(path: Path) -> None:
    store = Store(path)
    trips = [TripBuilder(trip_bytes(number)) for number in (1, 2)]
    link = Link(store)
    for trip in trips:
        trip.add()
        for line in lines_for(trip):
            link.answer(line)
    assert len(store.trip_ids()) == 2
    for trip, trip_id in zip(trips, reversed(store.trip_ids()), strict=True):
        assert store.load(trip_id).records == trip.records


def test_cc05_what_was_received_cannot_be_changed(path: Path) -> None:
    store = Store(path)
    link = Link(store)
    for line in lines_for(example()):
        link.answer(line)
    store.note_export(store.trip_ids()[0], 5, 10, bytes(32))
    database = sqlite3.connect(path)
    for table, column in (("trips", "data"), ("records", "data"), ("exports", "sha256")):
        with pytest.raises(sqlite3.IntegrityError, match="never changes"):
            database.execute(f"UPDATE {table} SET {column} = x'00'")
        with pytest.raises(sqlite3.IntegrityError, match="never changes"):
            database.execute(f"DELETE FROM {table}")


def test_cc05_a_change_in_the_file_is_noticed(path: Path) -> None:
    store = Store(path)
    link = Link(store)
    for line in lines_for(example()):
        link.answer(line)
    database = sqlite3.connect(path)
    database.execute("DROP TRIGGER records_no_update")
    database.execute("UPDATE records SET data = zeroblob(64) WHERE sequence = 2")
    database.commit()
    with pytest.raises(BadDataError):
        store.load(store.trip_ids()[0]).decode()


def test_a_trip_that_does_not_exist(path: Path) -> None:
    for trip_id in ("00" * 32, "x"):
        with pytest.raises(KeyError):
            Store(path).load(trip_id)
