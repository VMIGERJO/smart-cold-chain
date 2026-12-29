"""Talks to the gateway board, one line of text at a time.

The lines are described in host_records.hpp. The board repeats what it gets no answer to, so a line
that is wrong only gets a "no".
"""

import logging
import re
import sqlite3
import time
import tty
from collections.abc import Callable, Iterable
from pathlib import Path

from cold_chain_gateway.records import BadDataError, hash_trip, stored_hash
from cold_chain_gateway.store import Store

_log = logging.getLogger(__name__)

_TRIP = re.compile(r"trip ([0-9a-f]{64})")
_RECORD = re.compile(r"record ([0-9a-f]{128}) ([0-9a-f]{64})")


class Link:
    def __init__(self, store: Store, now: Callable[[], float] = time.time) -> None:
        self._store = store
        self._now = now
        self._trip: bytes | None = None

    def answer(self, line: str) -> str:
        if trip := _TRIP.fullmatch(line):
            data = bytes.fromhex(trip[1])
            chain = self._store.open_trip(data)
            self._trip = hash_trip(data)
            return f"at {self._trip.hex()} {chain.next_sequence} {chain.last_hash.hex()}"
        if (record := _RECORD.fullmatch(line)) and self._trip is not None:
            data, previous = bytes.fromhex(record[1]), bytes.fromhex(record[2])
            self._store.save(self._trip, data, previous)
            return f"saved {stored_hash(data).hex()}"
        if line == "time":
            return f"time {int(self._now())}"
        raise BadDataError("unknown line")


def serve(lines: Iterable[str], send: Callable[[str], object], store: Store) -> None:
    """Answers every line until there are no more."""
    link = Link(store)
    for line in lines:
        try:
            answer = link.answer(line.rstrip("\r\n"))
        except (BadDataError, sqlite3.Error) as error:
            _log.warning("refused a line from the board: %s", error)
            answer = "no"
        send(f"{answer}\n")


def serve_port(port: Path, store: Store) -> None:
    """Answers a gateway board on a USB cable, until the cable is pulled out."""
    # Unbuffered, because a line has to be answered before the next one comes.
    with port.open("r+b", buffering=0) as board:
        tty.setraw(board.fileno())  # or the terminal would echo every line back to the board
        lines = (line.decode("ascii", errors="replace") for line in iter(board.readline, b""))
        serve(lines, lambda answer: board.write(answer.encode()), store)


def keep_serving_port(
    port: Path, store: Store, wait: Callable[[float], object] = time.sleep
) -> None:
    """Does that again every time the board is plugged in."""
    while True:
        try:
            serve_port(port, store)
        except OSError as error:
            _log.warning("no gateway board on %s: %s", port, error)
        wait(2)
