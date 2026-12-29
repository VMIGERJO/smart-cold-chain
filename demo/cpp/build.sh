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

# LiteRT for Microcontrollers, which runs the AI model. The same version as in ../CMakeLists.txt.
model=../firmware/components/cold_chain_model
litert=../build/litert-1.4.4
litert_hash=ffe90fa9cabceb1143d5b5759dca5e4af376978030700bb0c0232fea9fa5abc2
if [ ! -d "$litert" ]; then
  mkdir -p "$litert.new"
  curl --fail --silent --show-error --location --output "$litert.zip" \
    https://components-file.espressif.com/components/espressif/esp-tflite-micro/1.4.4/espressif__esp-tflite-micro-v1.4.4.zip
  echo "$litert_hash  $litert.zip" | shasum -a 256 --check --quiet
  (cd "$litert.new" && cmake -E tar xf "../$(basename "$litert").zip")
  mv "$litert.new" "$litert"
fi
litert_flags=(-std=c++17 -Oz -flto -w -fno-exceptions -fno-rtti -DTF_LITE_STATIC_MEMORY
  -DTF_LITE_STRIP_ERROR_STRINGS -isystem "$litert" -isystem "$litert/third_party/flatbuffers/include")
objects=../build/litert-wasm
mkdir -p "$objects"
while read -r source; do
  em++ "${litert_flags[@]}" -c "$litert/$source" -o "$objects/$(basename "$source" .cc).o" &
done <"$model/litert-sources.txt"
wait

em++ "${flags[@]}" -fno-exceptions -fno-rtti -DTF_LITE_STATIC_MEMORY -DTF_LITE_STRIP_ERROR_STRINGS \
  -isystem "$litert" -isystem "$litert/third_party/flatbuffers/include" -I "$model/include" \
  cpp/device.cpp "$core"/src/*.cpp "$model"/src/*.cpp "$objects"/*.o -o src/wasm/device.wasm
em++ "${flags[@]}" -fno-exceptions -fno-rtti cpp/gateway.cpp "$core"/src/*.cpp -o src/wasm/gateway.wasm
em++ "${flags[@]}" -fwasm-exceptions -I "$tests" -I "$simulation" \
  cpp/hardware.cpp "$simulation/cool_box.cpp" "$tests/simulated_flash.cpp" "$tests/simulated_probes.cpp" \
  "$tests/simulated_radio.cpp" "$core/src/lora.cpp" -o src/wasm/hardware.wasm
em++ "${flags[@]}" -fwasm-exceptions -I "$tests" -I "$simulation" \
  cpp/practice.cpp "$simulation/cool_box.cpp" "$simulation/practice_trip.cpp" \
  "$tests/simulated_probes.cpp" "$core/src/alarm.cpp" "$core/src/ds18b20.cpp" \
  -o src/wasm/practice.wasm
ls -l src/wasm
