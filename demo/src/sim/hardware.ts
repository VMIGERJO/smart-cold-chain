import { sha256 } from "@noble/hashes/sha2.js";
import type { Reading, SensorStatus, StoredRecord } from "./types.ts";

/** Thrown through the device code when the power fails. The device instance is then finished. */
export class PowerCut extends Error {}

const POWER_CUT = 2;
/** Starts the C++ global objects. The compiler picks this name. */
const INITIALIZE = "_initialize";

interface HardwareExports {
  memory: WebAssembly.Memory;
  [INITIALIZE]?: () => void;
  create: (sectors: number, seed: number) => void;
  transfer_address: () => number;
  flash_size: () => number;
  flash_read: (offset: number, size: number) => number;
  flash_write: (offset: number, size: number) => number;
  flash_erase: (offset: number) => number;
  illegal_writes: () => number;
  cut_power_after: (steps: number) => void;
  restore_power: () => void;
  bus_reset: () => number;
  bus_write: (byte: number) => void;
  bus_read: () => number;
  wait_ms: (milliseconds: number) => void;
  set_temperatures: (load: number, air: number) => void;
  set_load_plugged: (plugged: number) => void;
  set_shorted: (shorted: number) => void;
}

interface DeviceExports {
  memory: WebAssembly.Memory;
  [INITIALIZE]?: () => void;
  boot: () => number;
  measure: (seconds: number) => void;
  store: () => number;
  read_all: () => number;
  record_count: () => number;
  torn_count: () => number;
  damaged_count: () => number;
  capacity: () => number;
  free_slots: () => number;
}

export interface Modules {
  device: WebAssembly.Module;
  hardware: WebAssembly.Module;
}

/** The C++ library may ask for operating system calls, such as writing an error. None are needed. */
function systemCalls(module: WebAssembly.Module): WebAssembly.Imports {
  const calls: Record<string, WebAssembly.ModuleImports> = {};
  for (const { module: from, name, kind } of WebAssembly.Module.imports(module)) {
    if (from === "board" || kind !== "function") continue;
    (calls[from] ??= {})[name] = () => {
      throw new Error(`The simulation stopped in ${name}`);
    };
  }
  return calls;
}

/** The simulated flash and probes. They outlive the device, as real parts do. */
export class Hardware {
  readonly #exports: HardwareExports;

  constructor(modules: Modules, sectors: number, seed: number) {
    const instance = new WebAssembly.Instance(modules.hardware, systemCalls(modules.hardware));
    this.#exports = instance.exports as unknown as HardwareExports;
    this.#exports[INITIALIZE]?.();
    this.#exports.create(sectors, seed);
  }

  /** Cuts the power after this many more bytes have been written. */
  cutPowerAfter(bytes: number): void {
    this.#exports.cut_power_after(bytes);
  }
  restorePower(): void {
    this.#exports.restore_power();
  }
  setTemperatures(load: number, air: number): void {
    this.#exports.set_temperatures(load, air);
  }
  setLoadPlugged(plugged: boolean): void {
    this.#exports.set_load_plugged(Number(plugged));
  }
  setShorted(shorted: boolean): void {
    this.#exports.set_shorted(Number(shorted));
  }
  /** Writes that broke the rules of flash memory. Must stay 0. */
  get illegalWrites(): number {
    return this.#exports.illegal_writes();
  }

  /** The functions that the device code calls instead of real pins and chips. */
  board(deviceMemory: () => WebAssembly.Memory): WebAssembly.ModuleImports {
    const chip = this.#exports;
    const transfer = (size: number): Uint8Array =>
      new Uint8Array(chip.memory.buffer, chip.transfer_address(), size);
    const inDevice = (address: number, size: number): Uint8Array =>
      new Uint8Array(deviceMemory().buffer, address, size);
    const orPowerCut = (result: number): number => {
      if (result === POWER_CUT) throw new PowerCut();
      return result;
    };
    return {
      flash_size: chip.flash_size,
      flash_read: (offset: number, address: number, size: number) => {
        const result = chip.flash_read(offset, size);
        if (result) inDevice(address, size).set(transfer(size));
        return result;
      },
      flash_write: (offset: number, address: number, size: number) => {
        transfer(size).set(inDevice(address, size));
        return orPowerCut(chip.flash_write(offset, size));
      },
      flash_erase: (offset: number) => orPowerCut(chip.flash_erase(offset)),
      bus_reset: chip.bus_reset,
      bus_write: chip.bus_write,
      bus_read: chip.bus_read,
      wait_ms: chip.wait_ms,
      sha256: (address: number, size: number, out: number) => {
        inDevice(out, 32).set(sha256(inDevice(address, size)));
        return 1;
      },
    };
  }
}

/** One run of the device, from power on to power off. */
export class Device {
  readonly #exports: DeviceExports;
  #measured: Reading | undefined;
  #records: StoredRecord[] = [];

  constructor(modules: Modules, hardware: Hardware) {
    const board = {
      ...hardware.board(() => this.#exports.memory),
      on_measured: (
        seconds: number,
        load: number,
        loadStatus: SensorStatus,
        air: number,
        airStatus: SensorStatus,
      ) => {
        this.#measured = { seconds, load, loadStatus, air, airStatus };
      },
      on_record: (sequence: number, seconds: number, ...rest: number[]) => {
        const [load = 0, loadStatus = 0, air = 0, airStatus = 0] = rest;
        this.#records.push({
          sequence,
          seconds,
          load,
          loadStatus: loadStatus as SensorStatus,
          air,
          airStatus: airStatus as SensorStatus,
        });
      },
    };
    const instance = new WebAssembly.Instance(modules.device, {
      ...systemCalls(modules.device),
      board,
    });
    this.#exports = instance.exports as unknown as DeviceExports;
    this.#exports[INITIALIZE]?.();
    this.#check(this.#exports.boot());
  }

  #check(status: number): void {
    if (status !== 0) throw new Error(`The record log reported status ${status}`);
  }

  measure(seconds: number): Reading {
    this.#exports.measure(seconds);
    if (!this.#measured) throw new Error("No reading came back");
    return this.#measured;
  }

  /** Stores the last reading. Returns only when it is confirmed to be in flash. */
  store(): void {
    this.#check(this.#exports.store());
  }

  /** Every intact record in flash, oldest first. */
  readAll(): StoredRecord[] {
    this.#records = [];
    this.#check(this.#exports.read_all());
    return this.#records;
  }

  get summary(): {
    records: number;
    torn: number;
    damaged: number;
    capacity: number;
    free: number;
  } {
    const device = this.#exports;
    return {
      records: device.record_count(),
      torn: device.torn_count(),
      damaged: device.damaged_count(),
      capacity: device.capacity(),
      free: device.free_slots(),
    };
  }
}
