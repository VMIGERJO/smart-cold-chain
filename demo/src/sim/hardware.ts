import { sha256 } from "@noble/hashes/sha2.js";
import type {
  Calibration,
  CalibrationPoint,
  Reading,
  SendStatus,
  SensorStatus,
  StoredRecord,
} from "./types.ts";

/** Thrown through the device code when the power fails. The device instance is then finished. */
export class PowerCut extends Error {}

const POWER_CUT = 2;
/** The same numbers as SimulatedAir::Side in simulated_radio.hpp. */
const DEVICE = 0;
const GATEWAY = 1;
type Side = typeof DEVICE | typeof GATEWAY;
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
  radio_send: (side: Side, size: number) => number;
  radio_receive: (side: Side, timeoutMs: number) => number;
  set_in_reach: (inReach: number) => void;
  now_micros: () => number;
  set_minute: (minute: number) => void;
  airtime_last_hour: (side: Side) => number;
  set_temperatures: (load: number, air: number) => void;
  set_load_error: (at20: number, perDegree: number, perDegreeSquared: number) => void;
  set_load_plugged: (plugged: number) => void;
  set_shorted: (shorted: number) => void;
}

interface DeviceExports {
  memory: WebAssembly.Memory;
  [INITIALIZE]?: () => void;
  boot: () => number;
  load_calibration: () => number;
  measure_point: (index: number, reference: number) => number;
  store_calibration: (seconds: number) => number;
  measure: (seconds: number) => void;
  store: () => number;
  send: () => number;
  read_all: () => number;
  record_count: () => number;
  torn_count: () => number;
  damaged_count: () => number;
  capacity: () => number;
  free_slots: () => number;
}

interface GatewayExports {
  memory: WebAssembly.Memory;
  [INITIALIZE]?: () => void;
  listen: () => number;
}

export interface Modules {
  device: WebAssembly.Module;
  gateway: WebAssembly.Module;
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

/** The simulated flash, probes and radio waves. They outlive the device, as real parts do. */
export class Hardware {
  readonly #exports: HardwareExports;
  /** What the gateway does while the device waits for an answer. */
  onDeviceListens: (() => void) | undefined;

  /** One sector more than the records need, for the calibrations. */
  constructor(modules: Modules, sectors: number, seed: number) {
    const instance = new WebAssembly.Instance(modules.hardware, systemCalls(modules.hardware));
    this.#exports = instance.exports as unknown as HardwareExports;
    this.#exports[INITIALIZE]?.();
    this.#exports.create(sectors + 1, seed);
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
  /** How far the load probe is off: a curve around 20 °C, in degrees. */
  setLoadError(at20: number, perDegree: number, perDegreeSquared: number): void {
    this.#exports.set_load_error(at20, perDegree, perDegreeSquared);
  }
  setLoadPlugged(plugged: boolean): void {
    this.#exports.set_load_plugged(Number(plugged));
  }
  setShorted(shorted: boolean): void {
    this.#exports.set_shorted(Number(shorted));
  }
  setInReach(inReach: boolean): void {
    this.#exports.set_in_reach(Number(inReach));
  }
  setMinute(minute: number): void {
    this.#exports.set_minute(minute);
  }
  /** Seconds that the device was transmitting in the last hour. */
  get airtime(): number {
    return this.#exports.airtime_last_hour(DEVICE) / 1e6;
  }
  /** Writes that broke the rules of flash memory. Must stay 0. */
  get illegalWrites(): number {
    return this.#exports.illegal_writes();
  }

  /** The functions that the device and the gateway call instead of real pins and chips. */
  board(
    deviceMemory: () => WebAssembly.Memory,
    side: Side = DEVICE,
  ): WebAssembly.ModuleImports {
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
      now_micros: chip.now_micros,
      radio_send: (address: number, size: number) => {
        transfer(size).set(inDevice(address, size));
        return chip.radio_send(side, size);
      },
      radio_receive: (address: number, timeoutMs: number) => {
        if (side === DEVICE) this.onDeviceListens?.();
        const size = chip.radio_receive(side, timeoutMs);
        inDevice(address, size).set(transfer(size));
        return size;
      },
      sha256: (address: number, size: number, out: number) => {
        inDevice(out, 32).set(sha256(inDevice(address, size)));
        return 1;
      },
    };
  }
}

/** The numbers in the order that device.cpp passes them. */
function toReading(seconds: number, numbers: readonly number[]): Reading {
  const [load = 0, loadStatus = 0, loadCalibration = 0, air = 0, airStatus = 0] = numbers;
  return {
    seconds,
    load,
    loadStatus: loadStatus as SensorStatus,
    loadCalibration,
    air,
    airStatus: airStatus as SensorStatus,
  };
}

/** The other end of the radio link. It has power all the time. */
export class Gateway {
  readonly #exports: GatewayExports;
  /** Checked by the gateway, oldest first. */
  readonly received: StoredRecord[] = [];

  constructor(modules: Modules, hardware: Hardware) {
    const instance = new WebAssembly.Instance(modules.gateway, {
      ...systemCalls(modules.gateway),
      board: {
        ...hardware.board(() => this.#exports.memory, GATEWAY),
        on_record: (sequence: number, seconds: number, ...rest: number[]) => {
          this.received.push({ sequence, ...toReading(seconds, rest) });
        },
      },
    });
    this.#exports = instance.exports as unknown as GatewayExports;
    this.#exports[INITIALIZE]?.();
    hardware.onDeviceListens = () => this.#exports.listen();
  }
}

/** One run of the device, from power on to power off. */
export class Device {
  readonly #exports: DeviceExports;
  #measured: Reading | undefined;
  #records: StoredRecord[] = [];
  #calibration: { number: number; points: CalibrationPoint[] } | undefined;

  constructor(modules: Modules, hardware: Hardware) {
    const board = {
      ...hardware.board(() => this.#exports.memory),
      on_measured: (seconds: number, ...rest: number[]) => {
        this.#measured = toReading(seconds, rest);
      },
      on_record: (sequence: number, seconds: number, ...rest: number[]) => {
        this.#records.push({ sequence, ...toReading(seconds, rest) });
      },
      on_calibration_point: (number: number, measured: number, reference: number) => {
        if (this.#calibration?.number !== number) this.#calibration = { number, points: [] };
        this.#calibration.points.push({ measured, reference });
      },
    };
    const instance = new WebAssembly.Instance(modules.device, {
      ...systemCalls(modules.device),
      board,
    });
    this.#exports = instance.exports as unknown as DeviceExports;
    this.#exports[INITIALIZE]?.();
    this.#check(this.#exports.boot());
    this.#loadCalibration();
  }

  #loadCalibration(): void {
    this.#calibration = undefined;
    const status = this.#exports.load_calibration();
    if (status !== 0) throw new Error(`The calibration store reported status ${status}`);
  }

  /** The calibration in use, as read back from flash. */
  get calibration(): Calibration | undefined {
    return this.#calibration;
  }

  /** Measures one of the three points. Returns false if the probe fails or is not steady. */
  measurePoint(index: number, reference: number): boolean {
    return this.#exports.measure_point(index, reference) === 0;
  }

  /** Stores the three points and starts using them. Returns false if the device refuses them. */
  storeCalibration(seconds: number): boolean {
    if (this.#exports.store_calibration(seconds) !== 0) return false;
    this.#loadCalibration();
    return true;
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

  /** Sends what the gateway does not have yet, as far as the airtime allows. */
  send(): SendStatus {
    return this.#exports.send() as SendStatus;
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
