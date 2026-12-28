# Live demo

The page at coldchain.jordivanmigerode.be. It runs the C++ code of this repository in the browser, on simulated hardware.

## How it works

- `cpp/device.cpp` compiles the real probe driver and record log to WebAssembly, a format that browsers can run.
- `cpp/gateway.cpp` does the same with the receiving end of the radio link.
- `cpp/hardware.cpp` does the same with the flash, probe and radio simulators from `../tests`.
- `src/sim` connects the three. A power cut stops the device code in the middle of a write and throws that instance away, so its memory is really gone. Switching on starts a new instance, which finds only the flash.
- The last sector of the simulated flash holds the calibrations, apart from the records.
- `src/sim/check.ts` keeps its own list of confirmed readings, and compares it with what the device reads back after each cut, and with what the gateway received.
- `src/views` is the page, in Preact. The general look comes from the [ui-kit](https://github.com/VMIGERJO/ui-kit) package.

SHA-256 comes from the `@noble/hashes` library. The memory is 64 KB instead of 4 MB, so a visitor can see it fill.

## Commands

| Command         | What it does                                                                  |
| --------------- | ----------------------------------------------------------------------------- |
| `bun install`   | Install packages                                                              |
| `bun run wasm`  | Compile the C++ code. Installs Emscripten (about 1.5 GB) if `em++` is missing |
| `bun run dev`   | Page with live reload                                                         |
| `bun run check` | Format, lint, types, tests and build                                          |

To avoid installing Emscripten, download the compiled files from the latest run on GitHub:

```bash
gh run download --name wasm --dir demo/src/wasm
```

## Publishing

Cloudflare builds every push to `main` and publishes it only if the C++ tests and `bun run check` pass. Otherwise the old version stays online.

## After a milestone

Connect the new part in `cpp` and `src/sim`, show it on the page, and change its kind in `src/views/Parts.tsx`.
