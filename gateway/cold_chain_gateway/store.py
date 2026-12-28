"""Keeps received trips in SQLite. Records are added and never changed."""

import sqlite3
from collections.abc import Generator
from contextlib import contextmanager
from dataclasses import dataclass
from pathlib import Path

from cold_chain_gateway.records import (
    BadDataError,
    Chain,
    Record,
    Trip,
    hash_trip,
    read_chain,
    stored_hash,
)

_SCHEMA = """
CREATE TABLE IF NOT EXISTS trips (
    id BLOB PRIMARY KEY,
    data BLOB NOT NULL,
    received_at INTEGER NOT NULL DEFAULT (unixepoch())
) STRICT;
CREATE TABLE IF NOT EXISTS records (
    trip BLOB NOT NULL REFERENCES trips (id),
    sequence INTEGER NOT NULL,
    data BLOB NOT NULL,
    previous BLOB,  -- only after a gap
    received_at INTEGER NOT NULL DEFAULT (unixepoch()),
    PRIMARY KEY (trip, sequence)
) STRICT, WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS exports (
    trip BLOB NOT NULL REFERENCES trips (id),
    made_at INTEGER NOT NULL,
    records INTEGER NOT NULL,
    sha256 BLOB NOT NULL
) STRICT;
"""
_TABLES = ("trips", "records", "exports")
_ACTIONS = ("UPDATE", "DELETE")


@dataclass(frozen=True)
class StoredTrip:
    data: bytes
    records: list[bytes]
    gaps: dict[int, bytes]

    @property
    def id(self) -> str:
        return hash_trip(self.data).hex()

    def decode(self) -> tuple[Trip, list[Record]]:
        """Checks every hash again, so a change in the database file is noticed."""
        return read_chain(self.data, self.records, self.gaps)


class Store:
    """One connection to the database. Each thread needs its own Store."""

    def __init__(self, path: Path) -> None:
        self._database = sqlite3.connect(path, autocommit=True)
        self._database.execute("PRAGMA journal_mode = WAL")
        # A record may only be confirmed when it survives a power cut of this computer.
        self._database.execute("PRAGMA synchronous = FULL")
        self._database.execute("PRAGMA foreign_keys = ON")
        self._database.executescript(_SCHEMA)
        for table in _TABLES:
            for action in _ACTIONS:
                self._database.execute(
                    f"CREATE TRIGGER IF NOT EXISTS {table}_no_{action.lower()} "
                    f"BEFORE {action} ON {table} "
                    "BEGIN SELECT RAISE(ABORT, 'what was received never changes'); END"
                )
        self._chains: dict[bytes, Chain] = {}

    def close(self) -> None:
        self._database.close()

    def open_trip(self, data: bytes) -> Chain:
        """Stores the trip if it is new. Returns how far its records are."""
        chain = Chain(data)  # refuses data that is not a trip
        trip_id = hash_trip(data)
        self._database.execute(
            "INSERT INTO trips (id, data) VALUES (?, ?) ON CONFLICT DO NOTHING", (trip_id, data)
        )
        last = self._database.execute(
            "SELECT sequence, data FROM records WHERE trip = ? ORDER BY sequence DESC LIMIT 1",
            (trip_id,),
        ).fetchone()
        if last is not None:
            chain.next_sequence = last[0] + 1
            chain.last_hash = stored_hash(last[1])
        self._chains[trip_id] = chain
        return chain

    def save(self, trip_id: bytes, data: bytes, previous: bytes) -> None:
        """Returns only when the record is stored for good. Raises BadDataError if it is wrong."""
        chain = self._chains.get(trip_id)
        if chain is None:
            raise BadDataError("the trip of this record is not open")
        after = Chain(self._trip_data(trip_id))
        after.next_sequence, after.last_hash = chain.next_sequence, chain.last_hash
        record = after.add(data, previous)
        gap = previous if previous != chain.last_hash else None
        self._database.execute(
            "INSERT INTO records (trip, sequence, data, previous) VALUES (?, ?, ?, ?)",
            (trip_id, record.sequence, data, gap),
        )
        self._chains[trip_id] = after

    def _trip_data(self, trip_id: bytes) -> bytes:
        row = self._database.execute("SELECT data FROM trips WHERE id = ?", (trip_id,)).fetchone()
        if row is None:
            raise KeyError(trip_id.hex())
        data: bytes = row[0]
        return data

    def trip_ids(self) -> list[str]:
        """Newest first."""
        rows = self._database.execute("SELECT id FROM trips ORDER BY received_at DESC, rowid DESC")
        return [row[0].hex() for row in rows]

    def load(self, trip_id: str) -> StoredTrip:
        """Raises KeyError if there is no such trip."""
        try:
            key = bytes.fromhex(trip_id)
        except ValueError:
            raise KeyError(trip_id) from None
        data = self._trip_data(key)
        rows = self._database.execute(
            "SELECT sequence, data, previous FROM records WHERE trip = ? ORDER BY sequence", (key,)
        ).fetchall()
        return StoredTrip(
            data,
            [row[1] for row in rows],
            {row[0]: row[2] for row in rows if row[2] is not None},
        )

    def note_export(self, trip_id: str, made_at: int, records: int, sha256: bytes) -> None:
        self._database.execute(
            "INSERT INTO exports (trip, made_at, records, sha256) VALUES (?, ?, ?, ?)",
            (bytes.fromhex(trip_id), made_at, records, sha256),
        )

    def exports(self, trip_id: str) -> list[tuple[int, int, str]]:
        """When each report was made, how many records it has, and its hash."""
        rows = self._database.execute(
            "SELECT made_at, records, sha256 FROM exports WHERE trip = ? ORDER BY rowid",
            (bytes.fromhex(trip_id),),
        )
        return [(row[0], row[1], row[2].hex()) for row in rows]


@contextmanager
def open_store(path: Path) -> Generator[Store]:
    store = Store(path)
    try:
        yield store
    finally:
        store.close()
