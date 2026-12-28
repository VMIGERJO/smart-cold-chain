#!/usr/bin/env bash
# Compiles the C++ code to WebAssembly. Uses em++ from the PATH, or else installs the pinned
# version in demo/.emsdk (about 1.5 GB). GitHub and Cloudflare run this; a Mac does not need to.
set -euo pipefail
cd "$(dirname "$0")/.."
version=7.0.5

if ! command -v em++ >/dev/null; then
  if [ ! -d .emsdk ]; then
    git clone --quiet --depth 1 --branch "$version" https://github.com/emscripten-core/emsdk.git .emsdk
  fi
  .emsdk/emsdk install "$version"
  .emsdk/emsdk activate "$version"
  # shellcheck disable=SC1091
  source .emsdk/emsdk_env.sh
fi

core=../firmware/components/cold_chain_core
tests=../tests
simulation=../simulation
flags=(-std=c++17 -Oz -flto -Wall -Wextra -Werror -sSTANDALONE_WASM --no-entry -I "$core/include")
mkdir -p src/wasm

em++ "${flags[@]}" -fno-exceptions -fno-rtti cpp/device.cpp "$core"/src/*.cpp -o src/wasm/device.wasm
em++ "${flags[@]}" -fno-exceptions -fno-rtti cpp/gateway.cpp "$core"/src/*.cpp -o src/wasm/gateway.wasm
em++ "${flags[@]}" -fwasm-exceptions -I "$tests" -I "$simulation" \
  cpp/hardware.cpp "$simulation/cool_box.cpp" "$tests/simulated_flash.cpp" "$tests/simulated_probes.cpp" \
  "$tests/simulated_radio.cpp" "$core/src/lora.cpp" -o src/wasm/hardware.wasm
em++ "${flags[@]}" -fwasm-exceptions -I "$tests" -I "$simulation" \
  cpp/practice.cpp "$simulation/cool_box.cpp" "$simulation/practice_trip.cpp" \
  "$tests/simulated_probes.cpp" "$core/src/alarm.cpp" "$core/src/ds18b20.cpp" \
  -o src/wasm/practice.wasm
ls -l src/wasm
