"""Pairing (CC-05), with two pretended boards behind real terminal devices."""

import hashlib
import os
import pty
import threading
from collections.abc import Callable
from pathlib import Path

import pytest

from cold_chain_gateway.pairing import PairingError, pair


def answer(line: str) -> str:
    key = bytes.fromhex(line.removeprefix("key "))
    assert len(key) == 32
    return f"ok key {hashlib.sha256(key).hexdigest()[:8]}"


class Board:
    """Reads one line, and answers it after a line about something else."""

    def __init__(self, reply: Callable[[str], str]) -> None:
        self._end, board = pty.openpty()
        self.port = Path(os.ttyname(board))
        self._board = board  # kept open, or the other end would close
        self.received = ""
        self._reply = reply
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def _run(self) -> None:
        line = b""
        while not line.endswith(b"\n"):
            line += os.read(self._end, 100)
        self.received = line.decode().strip()
        os.write(self._end, f"time\n{self._reply(self.received)}\n".encode())


def test_cc05_both_boards_get_the_same_new_key(capsys: pytest.CaptureFixture[str]) -> None:
    keys = set()
    for _ in range(2):
        logger, gateway = Board(answer), Board(answer)
        start = pair(logger.port, gateway.port, patience=5)
        assert logger.received == gateway.received
        assert answer(logger.received) == f"ok key {start}"
        keys.add(logger.received)
    assert len(keys) == 2
    assert capsys.readouterr().out == ""


@pytest.mark.parametrize(
    ("logger", "gateway", "words"),
    [
        (answer, lambda _: "not saved", "gateway says: not saved"),
        (lambda _: "unknown command", answer, "logger says: unknown command"),
        (lambda _: "ok key 00000000", answer, "different keys"),
        (lambda _: "?", answer, "logger says: no answer"),
    ],
)
def test_cc05_says_which_board_failed(
    logger: Callable[[str], str], gateway: Callable[[str], str], words: str
) -> None:
    with pytest.raises(PairingError, match=words):
        pair(Board(logger).port, Board(gateway).port, patience=1)
