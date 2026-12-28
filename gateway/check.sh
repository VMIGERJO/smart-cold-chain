#!/usr/bin/env bash
# Lint, types and tests. Needs the program ../build/cold_chain_trip, see the main README.
set -euo pipefail
cd "$(dirname "$0")"

uv sync --frozen --quiet
uv run --frozen ruff format --check .
uv run --frozen ruff check .
uv run --frozen ty check .
uv run --frozen pytest
