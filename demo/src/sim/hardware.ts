import { gcm } from "@noble/ciphers/aes.js";
import { sha256 } from "@noble/hashes/sha2.js";
import type { Packing } from "./box.ts";
import {
  type Alarm,
  type Calibration,
  type CalibrationPoint,
  type Lid,
  FORECAST_MINUTES,
  type Profile,
  type Reading,
  SCREEN,
  type SendStatus,
  type SensorStatus,
  type Signals,
  type StoredRecord,
  type Trip,
  type TripBytes,
  type Warning,
} from "./types.ts";

/** Thrown through the device code when the power fails. The device instance is then finished. */
export class PowerCut extends Error {}

const POWER_CUT = 2;
/** For the calibrations (one), the trips (two) and the radio key (two), besides the sectors for records. */
const OTHER_SECTORS = 5;
/** The same numbers as TripStatus and StartStatus in C++. */
const NO_TRIP = 1;
const NOT_SENT = 1;
const TRIP_SIZE = 32;
const RECORD_SIZE = 64;
const HASH_SIZE = 32;
const KEY_SIZE = 32;
const NONCE_SIZE = 12;
const TAG_SIZE = 16;
/** The same numbers as SimulatedAir::Side in simulated_radio.hpp. */
const DEVICE = 0;
const GATEWAY = 1;
type Side = typeof DEVICE | typeof GATEWAY;
/** Those of aes_gcm in device.cpp: first a 1 to open or a 0 to seal, then addresses and sizes. */
type AesArguments = [
  open: number,
  key: number,
  nonce: number,
  extra: number,
  extraSize: number,
  input: number,
  size: number,
  out: number,
];
/** Starts the C++ global objects. The compiler picks this name. */
export const INITIALIZE = "_initialize";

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
  radio_intrude: (size: number) => void;
  set_in_reach: (inReach: number) => void;
  now_micros: () => number;
  set_minute: (minute: number) => void;
  airtime_last_hour: (side: Side) => number;
  pack_box: (loadKg: number, load: number, iceKg: number, ice: number) => void;
  box_minute: (outside: number, lidOpen: number) => void;
  box_load: () => number;
  box_frozen: () => number;
  set_temperatures: (load: number, air: number) => void;
  set_load_error: (at20: number, perDegree: number, perDegreeSquared: number) => void;
  set_load_plugged: (plugged: number) => void;
  set_shorted: (shorted: number) => void;
}

interface DeviceExports {
  memory: WebAssembly.Memory;
  [INITIALIZE]?: () => void;
  boot: () => number;
  key_address: () => number;
  pair: () => number;
  see_lid: (isOpen: number) => void;
  start_trip: (profile: Profile, seconds: number) => number;
  show_trip: () => void;
  sound: () => number;
  light: () => number;
  display: () => number;
  draw_screen: () => number;
  acknowledge: () => void;
  load_calibration: () => number;
  measure_point: (index: number, reference: number) => number;
  store_calibration: (seconds: number) => number;
  measure: (seconds: number) => void;
  store: () => number;
  send: () => number;
  look_ahead: () => number;
  forecast: (index: number) => number;
  warning: () => number;
  load_model: (damaged: number) => void;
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
  key_address: () => number;
  pair: () => number;
  listen: () => number;
}

export interface Modules {
  device: WebAssembly.Module;
  gateway: WebAssembly.Module;
  hardware: WebAssembly.Module;
  practice: WebAssembly.Module;
}

/** The C++ library may ask for operating system calls, such as writing an error. None are needed. */
export function systemCalls(module: WebAssembly.Module): WebAssembly.Imports {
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
  batteryMillivolts = 5150;
  /** The last message of the logger, as anyone nearby can receive it. */
  lastSent: Uint8Array | undefined;

  /** `sectors` is the memory for records. */
  constructor(modules: Modules, sectors: number, seed: number) {
    const instance = new WebAssembly.Instance(modules.hardware, systemCalls(modules.hardware));
    this.#exports = instance.exports as unknown as HardwareExports;
    this.#exports[INITIALIZE]?.();
    this.#exports.create(sectors + OTHER_SECTORS, seed);
  }

  /** Cuts the power after this many more bytes have been written. */
  cutPowerAfter(bytes: number): void {
    this.#exports.cut_power_after(bytes);
  }
  restorePower(): void {
    this.#exports.restore_power();
  }
  /** Puts a newly packed cool box around the load probe. Weights in kg, temperatures in °C. */
  packBox({ loadKg, load, iceKg, ice }: Packing): void {
    this.#exports.pack_box(loadKg, load, iceKg, ice);
  }
  /** One minute passes in the box. Returns the real temperature of the load. */
  boxMinute(outside: number, lidOpen: boolean): number {
    this.#exports.box_minute(outside, Number(lidOpen));
    return this.#exports.box_load();
  }
  /** The part of the ice that has not melted, from 0 to 1. */
  get frozen(): number {
    return this.#exports.box_frozen();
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
  /** Someone else sends this to the gateway. */
  intrude(message: Uint8Array): void {
    const { memory, transfer_address: address } = this.#exports;
    new Uint8Array(memory.buffer, address(), message.length).set(message);
    this.#exports.radio_intrude(message.length);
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
        if (side === DEVICE) this.lastSent = inDevice(address, size).slice();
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
      battery_millivolts: () => this.batteryMillivolts,
      aes_gcm: (...numbers: AesArguments) => {
        const [open, key, nonce, extra, extraSize, input, size, out] = numbers;
        const cipher = gcm(
          inDevice(key, KEY_SIZE).slice(),
          inDevice(nonce, NONCE_SIZE).slice(),
          inDevice(extra, extraSize).slice(),
        );
        const message = inDevice(input, size).slice();
        try {
          const result = open ? cipher.decrypt(message) : cipher.encrypt(message);
          inDevice(out, open ? size - TAG_SIZE : size + TAG_SIZE).set(result);
          return 1;
        } catch {
          return 0; // the tag is wrong, so nobody with the key made this
        }
      },
    };
  }
}

/** The numbers in the order that device.cpp passes them. */
function toReading(seconds: number, numbers: readonly number[]): Reading {
  const [
    load = 0,
    loadStatus = 0,
    loadCalibration = 0,
    air = 0,
    airStatus = 0,
    alarm = 0,
    lid = 0,
    battery = 0,
  ] = numbers;
  return {
    seconds,
    load,
    loadStatus: loadStatus as SensorStatus,
    loadCalibration,
    air,
    airStatus: airStatus as SensorStatus,
    alarm: alarm as Alarm,
    lid: lid as Lid,
    battery,
  };
}

const sameBytes = (a: Uint8Array, b: Uint8Array): boolean =>
  a.length === b.length && a.every((byte, i) => byte === b[i]);

/** The other end of the radio link. It has power all the time. */
export class Gateway {
  readonly #exports: GatewayExports;
  #lastHash: Uint8Array = new Uint8Array(HASH_SIZE);
  /** Of the current trip, checked by the gateway, oldest first. */
  received: StoredRecord[] = [];
  /** The last message of the logger that the gateway accepted. */
  heard: Uint8Array | undefined;
  /** The current trip as it arrived. Undefined until the device has reported a trip. */
  bytes: TripBytes | undefined;

  constructor(modules: Modules, hardware: Hardware) {
    const instance = new WebAssembly.Instance(modules.gateway, {
      ...systemCalls(modules.gateway),
      board: {
        ...hardware.board(() => this.#exports.memory, GATEWAY),
        on_record: (sequence: number, seconds: number, ...rest: number[]) => {
          this.received.push({ sequence, ...toReading(seconds, rest) });
        },
        open_trip: (trip: number, hash: number, next: number, lastHash: number) =>
          this.#openTrip(
            this.#copy(trip, TRIP_SIZE),
            this.#copy(hash, HASH_SIZE),
            next,
            lastHash,
          ),
        save_record: (record: number, previous: number) =>
          this.#save(this.#copy(record, RECORD_SIZE), this.#copy(previous, HASH_SIZE)),
      },
    });
    this.#exports = instance.exports as unknown as GatewayExports;
    this.#exports[INITIALIZE]?.();
    hardware.onDeviceListens = () => {
      if (this.listen()) this.heard = hardware.lastSent;
    };
  }

  pair(key: Uint8Array): void {
    new Uint8Array(this.#exports.memory.buffer, this.#exports.key_address(), KEY_SIZE).set(key);
    if (!this.#exports.pair()) throw new Error("The gateway did not store the key");
  }

  /** Listens for one message. Returns whether the gateway accepted it. */
  listen(): boolean {
    return this.#exports.listen() !== 0;
  }

  #copy(address: number, size: number): Uint8Array {
    return new Uint8Array(this.#exports.memory.buffer).slice(address, address + size);
  }

  /** The device asks this after every start. The answer tells how far the gateway is. */
  #openTrip(trip: Uint8Array, hash: Uint8Array, next: number, lastHash: number): number {
    if (!this.bytes || !sameBytes(this.bytes.trip, trip)) {
      this.bytes = { trip, records: [], gaps: [] };
      this.received = [];
      this.#lastHash = hash;
    }
    const { buffer } = this.#exports.memory;
    new DataView(buffer).setUint32(next, (this.received.at(-1)?.sequence ?? -1) + 1, true);
    new Uint8Array(buffer, lastHash, HASH_SIZE).set(this.#lastHash);
    return 1;
  }

  #save(record: Uint8Array, previous: Uint8Array): number {
    if (!this.bytes) return 0;
    if (!sameBytes(previous, this.#lastHash)) {
      const sequence = new DataView(record.buffer).getUint32(4, true);
      this.bytes.gaps.push([sequence, previous]);
    }
    this.bytes.records.push(record);
    this.#lastHash = record.slice(-HASH_SIZE);
    return 1;
  }
}

/** One run of the device, from power on to power off. */
export class Device {
  readonly #exports: DeviceExports;
  #measured: Reading | undefined;
  #records: StoredRecord[] = [];
  #calibration: { number: number; points: CalibrationPoint[] } | undefined;
  /** Undefined on a new device. */
  trip: Trip | undefined;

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
      on_trip: (
        number: number,
        started: number,
        profile: Profile,
        low: number,
        high: number,
      ) => {
        this.trip = { number, started, profile, low, high };
      },
    };
    const instance = new WebAssembly.Instance(modules.device, {
      ...systemCalls(modules.device),
      board,
    });
    this.#exports = instance.exports as unknown as DeviceExports;
    this.#exports[INITIALIZE]?.();
    const status = this.#exports.boot();
    if (status !== NO_TRIP) {
      this.#check(status);
      this.#exports.show_trip();
    }
    this.#loadCalibration();
  }

  /** Stores the radio key in flash. */
  pair(key: Uint8Array): void {
    new Uint8Array(this.#exports.memory.buffer, this.#exports.key_address(), KEY_SIZE).set(key);
    if (!this.#exports.pair()) throw new Error("The device did not store the key");
  }

  seeLid(isOpen: boolean): void {
    this.#exports.see_lid(Number(isOpen));
  }

  /** Erases the log for a new trip. Returns false if the gateway does not have everything yet. */
  startTrip(profile: Profile, seconds: number): boolean {
    const status = this.#exports.start_trip(profile, seconds);
    if (status === NOT_SENT) return false;
    this.#check(status);
    this.#exports.show_trip();
    return true;
  }

  get signals(): Signals {
    const screen = this.#exports.draw_screen();
    const start = this.#exports.display();
    const memory = new Uint8Array(this.#exports.memory.buffer);
    return {
      sound: this.#exports.sound() !== 0,
      light: this.#exports.light() !== 0,
      text: new TextDecoder().decode(memory.slice(start, memory.indexOf(0, start))),
      screen: memory.slice(screen, screen + (SCREEN.width / 8) * SCREEN.height),
    };
  }

  /** Someone has seen the alarm, so the sound stops. */
  acknowledge(): void {
    this.#exports.acknowledge();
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

  /** The load temperature that the AI model expects at each of FORECAST_MINUTES, in hundredths. */
  lookAhead(): number[] | undefined {
    if (!this.#exports.look_ahead()) return undefined;
    return FORECAST_MINUTES.map((_minutes, index) => this.#exports.forecast(index));
  }

  /** A limit that is coming. */
  get warning(): Warning {
    return this.#exports.warning() as Warning;
  }

  /** Loads the AI model again. A damaged one misses its last byte. */
  loadModel(damaged: boolean): void {
    this.#exports.load_model(Number(damaged));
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
