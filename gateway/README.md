# Gateway program

Stores the trips that the gateway board passes on, shows them on a dashboard, and exports signed reports. How it works is in [docs/gateway.md](../docs/gateway.md).

## With a gateway board

```bash
uv run python -m cold_chain_gateway run --serial /dev/cu.usbmodem101
```

The name of the port differs for each computer. No real board has been on it yet.

The board and the logger need the same radio key. Connect both and pair them once:

```bash
uv run python -m cold_chain_gateway pair --logger /dev/cu.usbmodem101 --gateway /dev/cu.usbmodem201
```

This makes a new random key and shows only the start of its hash. Pairing again replaces the key.

## Try it with a simulated cool box

This needs the program from the main README (`cmake --build build`), [uv](https://docs.astral.sh/uv/) and, for the dashboard, `bun install` and `bun run dashboard` in `../demo`.

```bash
uv run python -m cold_chain_gateway run --simulate ../build/cold_chain_trip --lid-open 200-280 --power-off 350-390
```

The dashboard is then at http://localhost:8790. Records and the signing key are kept in `data`, which is not in Git. Everything after `--simulate` goes to the simulation. Add `--trip-number 2` at the end for a second trip.

## Check a report

```bash
uv run python -m cold_chain_gateway check trip-1-report.json --key <public key>
```

It prints `VALID` or `NOT VALID` with the reason. The public key is shown when the gateway starts.

## Tests

```bash
./check.sh
```

`records.py`, `summary.py` and `report.py` use only Python's standard library, because the live demo runs them in a browser.
