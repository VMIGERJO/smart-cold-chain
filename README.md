# Smart cold chain

A battery-powered sensor that travels with blood, vaccines or medicines, stores every reading and warns before a temperature limit is broken.

Status: all milestones are done in simulation. The complete firmware measures, stores, warns, sends and looks ahead in an emulated ESP32-S3, through power cuts and lost connections, and a signed report comes out at the end. Nothing has run on a real board yet. The hardware gates below come next.

Live demo: https://coldchain.jordivanmigerode.be. It runs this code in the browser, on simulated hardware.

- [Design of the record log](docs/record-log.md)
- [Design of the temperature probes](docs/temperature-probes.md)
- [Design of the calibration](docs/calibration.md)
- [Design of the radio link](docs/radio-link.md)
- [Design of trips and alarms](docs/trips.md)
- [Design of the gateway and the signed report](docs/gateway.md)
- [Design of the heat model and the practice trips](docs/heat-model.md)
- [Design of the forecast](docs/forecast.md)
- [Design of the firmware](docs/firmware.md)
- [Battery warning](docs/battery.md)
- [Environmental test plan](docs/environmental-test-plan.md)
- [M1 test report](docs/test-report-m1.md)
- [M2 test report](docs/test-report-m2.md)
- [M3 test report](docs/test-report-m3.md)
- [M4 test report](docs/test-report-m4.md)
- [M5 test report](docs/test-report-m5.md)
- [M6 test report](docs/test-report-m6.md)
- [M7 test report](docs/test-report-m7.md)
- [Test report of the lid switch, battery warning and encryption](docs/test-report-lid-battery-radio.md)

## Milestones

These need no hardware. Mocks, which are software stand-ins, replace the parts, and every result from a mock is labelled as simulated.

- [x] M1: Read two simulated sensors, with faults, and log to simulated flash; survive 100 random power cuts
- [x] M2: Three-point calibration calculated and stored, tested with invented reference readings
- [x] M3: Simulated radio with store-and-forward; no gaps after a one-hour outage, airtime within the duty cycle
- [x] M4: Dashboard, alarm profiles and signed export, shown end to end with a simulated cool box
- [x] M5: Practice runs from a heat model, with different loads, ice packs and lid openings
- [x] M6: AI model trained on simulated runs and compared with a straight-line trend; the alarm still works when the model fails
- [x] M7: Firmware run in Espressif's ESP32-S3 emulator on GitHub, and environmental test plan written

## Hardware gates

These come last, after all milestones. Until its gate is passed, a result that depends on real parts, people or journeys is not proven.

- [ ] Gate 1: First board: two real probes, 100 real power cuts and battery use measured
- [ ] Gate 2: Calibration against a reference thermometer at three points (CC-01)
- [ ] Gate 3: Radio: two boards, a real one-hour outage, and range with the box open and closed
- [ ] Gate 4: Complete device: 48 hours on battery, the case checks, and alarms by sound, light and text (CC-04, CC-10)
- [ ] Gate 5: At least 30 real cool-box runs with different loads, ice packs and lid openings
- [ ] Gate 6: AI verdict on real runs only; the AI stays only if it beats the straight-line trend (CC-07)
- [ ] Gate 7: Environmental checks run and the test report published

## Layout

| Folder | Contents |
| --- | --- |
| `firmware/components/cold_chain_core` | Device logic in C++17, without hardware calls. The radio rules, message encryption and hash-chained log come from [device-kit](https://github.com/VMIGERJO/device-kit) |
| `firmware/components/cold_chain_model` | The AI model, and the code that runs it with LiteRT for Microcontrollers |
| `model` | Trains that model with TensorFlow, on GitHub |
| `firmware/components/cold_chain_radio` | The driver for the SX1262 radio, on RadioLib |
| `firmware/components/esp_platform` | What needs the ESP32: flash, SHA-256, clock, pins, SPI and USB |
| `firmware/components/cold_chain_app` | The main program of the logger: its tasks and the watchdog |
| `firmware/logger`, `firmware/gateway` | The programs for the two boards |
| `firmware/emulator` | The logger for the emulator, with simulated chips below the drivers |
| `tests` | Tests for a laptop, with simulated probes and display. The simulated flash and radio come from device-kit |
| `simulation` | A heat model of a cool box, practice trips made with it, and a whole trip as a program: device, radio and gateway board, on simulated parts. Also the bench around the emulator |
| `gateway` | Storage, dashboard and signed reports, in Python. See [its README](gateway/README.md) |
| `demo` | The live demo: this code compiled for a browser, and the screens of the dashboard. See [its README](demo/README.md) |

## Run the tests

Needs CMake, Ninja and a C++17 compiler. GoogleTest, LiteRT for Microcontrollers and [device-kit](https://github.com/VMIGERJO/device-kit) are downloaded on the first build.

```bash
cmake -G Ninja -S . -B build && cmake --build build && ctest --test-dir build -j 8
```

The gateway has its own tests: `gateway/check.sh`, after the build above. GitHub builds the firmware at every push and runs it in the emulator, see `.github/workflows/check.yml`.

## Make the practice trips

```bash
build/cold_chain_practice_trips build/practice
```

This writes 1,000 simulated trips as CSV files, about 26 MB. They are not in Git, because the same seed makes them again. The files are described in [docs/heat-model.md](docs/heat-model.md).

All device names, readings and trips in this repository are invented.

## Licence

[MIT](LICENSE)
