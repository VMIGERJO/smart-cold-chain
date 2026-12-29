"""Gives a logger and a gateway board the same new radio key, over their USB cables.

The key is random and exists only in the two boards. It is not shown, not stored here and not in any
log. Pairing again makes another one, and the boards wipe the old key.
"""

import os
import secrets
import select
import time
import tty
from pathlib import Path

# The gateway board looks at its cable only between two radio messages, up to ten seconds apart.
_PATIENCE = 25.0


class PairingError(Exception):
    """The boards may now have different keys, so they can't talk to each other."""


def _ask(port: Path, command: str, patience: float) -> str:
    """Sends one line, and returns the answer to it."""
    with port.open("r+b", buffering=0) as board:
        tty.setraw(board.fileno())
        board.write(f"{command}\n".encode())
        received = b""
        end = time.monotonic() + patience
        while select.select([board], [], [], max(end - time.monotonic(), 0))[0]:
            received += os.read(board.fileno(), 256)
            *lines, received = received.split(b"\n")
            for line in lines:
                text = line.decode("ascii", errors="replace").strip()
                if text.startswith("ok key ") or text in ("not saved", "unknown command"):
                    return text
        return "no answer"


def pair(logger: Path, gateway: Path, patience: float = _PATIENCE) -> str:
    """Returns the start of the key's hash, which both boards told. Raises PairingError."""
    command = f"key {secrets.token_hex(32)}"
    answers = {}
    for name, port in (("gateway", gateway), ("logger", logger)):
        answers[name] = _ask(port, command, patience)
        if not answers[name].startswith("ok key "):
            raise PairingError(f"The {name} says: {answers[name]}.")
    if answers["gateway"] != answers["logger"]:
        raise PairingError("The two boards stored different keys.")
    return answers["logger"].removeprefix("ok key ")
