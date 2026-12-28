# Smart cold chain

A battery-powered sensor that travels with blood, vaccines or medicines, stores every reading and warns before a temperature limit is broken.

Status: milestone M1, storage. The record log works on simulated flash. Nothing has run on a real board yet, and no sensor is connected.

- [Design of the record log](docs/record-log.md)
- [M1 test report](docs/test-report-m1.md)

## Layout

| Folder | Contents |
| --- | --- |
| `firmware/components/cold_chain_core` | Device logic in C++17, without hardware calls |
| `firmware/components/esp_platform` | The parts of that logic that need the ESP32: flash and SHA-256 |
| `firmware/logger` | The M1 program for the board |
| `firmware/stack_check` | Checks that ESP-IDF, RadioLib and LiteRT build together. Not for a board |
| `tests` | Tests for a laptop, with simulated flash |

## Run the tests

Needs CMake, Ninja and a C++17 compiler. GoogleTest is downloaded on the first build.

```bash
cmake -G Ninja -S . -B build && cmake --build build && ctest --test-dir build -j 8
```

The firmware is built on GitHub at every push, see `.github/workflows/check.yml`.

All device names, readings and trips in this repository are invented.
