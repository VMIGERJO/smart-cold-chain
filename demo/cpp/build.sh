#!/usr/bin/env bash
# Compiles the C++ code to WebAssembly. Uses emcc from the PATH, or else installs the pinned
# version in demo/.emsdk (about 1.5 GB). GitHub and Cloudflare run this; a Mac does not need to.
set -euo pipefail
cd "$(dirname "$0")/.."
version=7.0.5

if ! command -v emcc >/dev/null; then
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
flags=(-std=c++17 -Oz -flto -Wall -Wextra -Werror -sSTANDALONE_WASM --no-entry -I "$core/include")
mkdir -p src/wasm

emcc "${flags[@]}" -fno-exceptions -fno-rtti cpp/device.cpp "$core"/src/*.cpp -o src/wasm/device.wasm
emcc "${flags[@]}" -fwasm-exceptions -I "$tests" \
  cpp/hardware.cpp "$tests/simulated_flash.cpp" "$tests/simulated_probes.cpp" -o src/wasm/hardware.wasm
ls -l src/wasm
