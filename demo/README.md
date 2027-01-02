# Live demo

The page at coldchain.jordivanmigerode.be. It runs the C++ code of this repository in the browser, on simulated hardware.

## How it works

- `cpp/device.cpp` compiles the real logger to WebAssembly, a format that browsers can run.
- The AI model runs in that same module, with LiteRT for Microcontrollers. `cpp/build.sh` downloads its source code.
- `cpp/gateway.cpp` does the same with the receiving end of the radio link.
- `cpp/hardware.cpp` does the same with the flash, probe and radio simulators from `../tests`, and the heat model of the cool box from `../simulation`.
- `cpp/practice.cpp` makes the same practice trips as the program `cold_chain_practice_trips`.
- `src/sim` connects the three. A power cut stops the device code in the middle of a write and throws that instance away, so its memory is really gone. Switching on starts a new instance, which finds only the flash.
- The last five sectors of the simulated flash hold the radio key, the trips and the calibrations, apart from the records.
- `src/report` runs the gateway's Python files with [Pyodide](https://pyodide.org/en/stable/), in a worker beside the page. The site serves Pyodide itself, about 6 MB compressed, and a browser downloads it only when someone asks for a report.
- `src/diagram` has the drawing of the portfolio page on jordivanmigerode.be. The page fills in the `data-live` texts, puts a row of memory squares in the logger, keeps the drawing in view and uses it as the menu.
- `src/views/wiring.ts` lists the real parts and their pins, for the drawing in the details of the logger. A test compares the pins with the firmware.
- `dashboard` is the screen of the gateway program. It shares its trip view with the demo and is not published.
- `src/sim/check.ts` keeps its own list of confirmed readings, and compares it with what the device reads back after each cut, and with what the gateway received.
- `src/views` is the page, in Preact. The general look comes from the [ui-kit](https://github.com/VMIGERJO/ui-kit) package.

SHA-256 comes from the `@noble/hashes` library and AES-256-GCM from `@noble/ciphers`. The page makes a new random radio key at every visit. The memory is 64 KB instead of 4 MB, so a visitor can see it fill.

## Commands

| Command             | What it does                                                                  |
| ------------------- | ----------------------------------------------------------------------------- |
| `bun install`       | Install packages                                                              |
| `bun run wasm`      | Compile the C++ code. Installs Emscripten (about 1.5 GB) if `em++` is missing |
| `bun run dev`       | Page with live reload                                                         |
| `bun run dashboard` | Build the dashboard for the gateway program                                   |
| `bun run check`     | Format, lint, types, tests and build                                          |

To avoid installing Emscripten, download the compiled files from the latest run on GitHub:

```bash
gh run download --name wasm --dir demo/src/wasm
```

## Publishing

GitHub runs the tests in C++ and Python and `bun run check` on every push. On `main` it then sends the site to Cloudflare, but only if they pass. Otherwise the old version stays online. It doesn't wait for the firmware job, which takes about ten minutes. The steps are in `.github/workflows/check.yml`. They need a Cloudflare token as the secret `CLOUDFLARE_API_TOKEN`, and the variable `CLOUDFLARE_ACCOUNT_ID`.

## After a milestone

Connect the new part in `cpp` and `src/sim`, show it in the details of its part (`src/views/Details.tsx`; the parts and where to click them are in `src/views/views.ts`), and change its kind in `src/views/Parts.tsx`.
