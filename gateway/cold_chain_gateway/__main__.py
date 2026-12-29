"""Starts the gateway, pairs two boards, or checks a report."""

import argparse
import logging
import subprocess
import sys
import threading
from datetime import UTC, datetime
from pathlib import Path

import uvicorn

from cold_chain_gateway.keys import load_or_create, verify
from cold_chain_gateway.link import keep_serving_port, serve
from cold_chain_gateway.pairing import PairingError, pair
from cold_chain_gateway.report import BadReportError, check_report, fingerprint
from cold_chain_gateway.store import open_store
from cold_chain_gateway.web import create_app


def receive_from(command: list[str], database: Path) -> int:
    """Runs a program that acts as the gateway board, and stores what it sends."""
    with (
        open_store(database) as store,
        subprocess.Popen(
            command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1
        ) as board,
    ):
        if board.stdin is None or board.stdout is None:
            raise RuntimeError("the program has no input or output")
        serve(board.stdout, board.stdin.write, store)
    return board.returncode


def _receive_from_board(port: Path, database: Path) -> None:
    with open_store(database) as store:
        keep_serving_port(port, store)


def _run(arguments: argparse.Namespace) -> int:
    arguments.data.mkdir(parents=True, exist_ok=True)
    database = arguments.data / "records.db"
    key = load_or_create(arguments.data / "signing-key.pem")
    print(f"Reports are signed with key {fingerprint(key.public)}")
    print(f"Public key: {key.public.hex()}")
    if arguments.simulate:
        threading.Thread(
            target=receive_from, args=(arguments.simulate, database), daemon=True
        ).start()
    if arguments.serial:
        threading.Thread(
            target=_receive_from_board, args=(arguments.serial, database), daemon=True
        ).start()
    screen = arguments.screen if arguments.screen.is_dir() else None
    uvicorn.run(create_app(database, key, screen), host="127.0.0.1", port=arguments.port)
    return 0


def _pair(arguments: argparse.Namespace) -> int:
    try:
        start = pair(arguments.logger, arguments.gateway)
    except (OSError, PairingError) as error:
        print(f"NOT PAIRED: {error} Run this again before a trip.")
        return 1
    print(f"PAIRED: both boards have a new key, and its hash starts with {start}")
    return 0


def _check(arguments: argparse.Namespace) -> int:
    keys = [bytes.fromhex(key) for key in arguments.key]
    try:
        checked = check_report(arguments.report.read_bytes(), keys, verify)
    except BadReportError as error:
        print(f"NOT VALID: {error}")
        return 1
    trip = checked.trip
    made_at = datetime.fromtimestamp(checked.made_at, UTC)
    print(f"VALID: signed on {made_at:%Y-%m-%d %H:%M} UTC, records unchanged")
    if trip.simulated:
        print("SIMULATED: these readings do not come from real probes")
    print(f"Trip {trip.number} of device {trip.device_id:016X}, {len(checked.records)} records")
    return 0


def main() -> int:
    logging.basicConfig(level=logging.INFO)
    parser = argparse.ArgumentParser(prog="cold_chain_gateway", description=__doc__)
    commands = parser.add_subparsers(required=True)

    run = commands.add_parser("run", help="receive records and show the dashboard")
    run.add_argument("--data", type=Path, default=Path("data"), help="folder for records and key")
    run.add_argument("--port", type=int, default=8790)
    run.add_argument("--screen", type=Path, default=Path("../demo/dist-dashboard"))
    run.add_argument("--serial", type=Path, help="the USB port of the gateway board")
    run.add_argument(
        "--simulate", nargs=argparse.REMAINDER, help="program that acts as the gateway board"
    )
    run.set_defaults(action=_run)

    pairing = commands.add_parser("pair", help="give two boards the same new radio key")
    pairing.add_argument("--logger", type=Path, required=True, help="the USB port of the logger")
    pairing.add_argument("--gateway", type=Path, required=True, help="that of the gateway board")
    pairing.set_defaults(action=_pair)

    check = commands.add_parser("check", help="check a signed report")
    check.add_argument("report", type=Path)
    check.add_argument("--key", action="append", required=True, help="a public key that you trust")
    check.set_defaults(action=_check)

    arguments = parser.parse_args()
    return arguments.action(arguments)


if __name__ == "__main__":
    sys.exit(main())
