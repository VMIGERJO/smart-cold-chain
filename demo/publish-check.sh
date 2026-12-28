#!/usr/bin/env bash
# What Cloudflare runs before it publishes the demo. A failure keeps the old version online.
set -euo pipefail
cd "$(dirname "$0")"
cmake -S .. -B ../build
cmake --build ../build --parallel 4
ctest --test-dir ../build --parallel 4 --output-on-failure
bun run wasm
bun run check
