import { type Choice, FIRST_CHOICE, outsideAir, packingFor } from "./box.ts";
import { checkRestart, countWrong, type RestartCheck } from "./check.ts";
import { Device, Gateway, Hardware, type Modules, PowerCut } from "./hardware.ts";
import {
  type Calibration,
  Profile,
  type Reading,
  SendStatus,
  type Signals,
  type StoredRecord,
  type Trip,
  type TripBytes,
  Warning,
} from "./types.ts";

/** 16 sectors hold 1,024 records. The planned board has 64 times more. */
const SECTORS = 16;
const RECORD_BYTES = 64;
/** For the whole pack of three cells, in millivolts. */
const GOOD_BATTERY = 5150;
const LOW_BATTERY = 4200;
/** An invented moment: 15 January 2027, 08:00 UTC. */
const FIRST_START = 1_800_000_000;
/** Hundredths of a degree. The corners and the middle of the range of CC-01. */
const REFERENCES = [-1000, 2000, 5000];

export type Slot = "record" | "torn";

export interface Restart extends RestartCheck {
  /** The unfinished write left half a record behind, which the device skipped. */
  skippedHalf: boolean;
}

/** The same message once more, or one with a changed bit. */
export type Intrusion = "repeated" | "changed";
/**
 * "late": the radio was blocked, so the copy is the first that the gateway hears of this message.
 * It takes that, because nothing in it has changed. "accepted" must never happen.
 */
export type IntrusionResult = "refused" | "late" | "accepted";

export const minuteOf = (trip: Trip, reading: Reading): number =>
  (reading.seconds - trip.started) / 60;

/** What the page shows. A new object after every change. */
export interface Snapshot {
  trip: Trip;
  /** The device refused to start a trip, because the gateway does not have everything yet. */
  startRefused: boolean;
  /** Undefined without power. */
  signals: Signals | undefined;
  /** What the AI model expects at each of FORECAST_MINUTES, in hundredths of a degree. */
  forecast: readonly number[] | undefined;
  warning: Warning;
  /** The model misses a byte, so the device refuses it. */
  modelDamaged: boolean;
  /** Since the start of the trip. */
  minute: number;
  powered: boolean;
  full: boolean;
  lidOpen: boolean;
  unplugged: boolean;
  shorted: boolean;
  /** Read back from the simulated flash. */
  records: readonly StoredRecord[];
  slots: readonly Slot[];
  capacity: number;
  /** Periods without power, in minutes. The last one is still open while the power is off. */
  outages: readonly { from: number; to: number | undefined }[];
  lastRestart: Restart | undefined;
  lostEver: number;
  /** The real load temperature at the last reading, in hundredths. Only a simulation knows it. */
  realLoad: number | undefined;
  /** The part of the ice that has not melted, from 0 to 1. */
  frozen: number;
  /** What went into the box. */
  packed: Choice;
  calibration: Calibration | undefined;
  /** The last attempt to calibrate failed, because the probe did. */
  calibrationFailed: boolean;
  /** The gateway is too far away for the radio. */
  outOfReach: boolean;
  /** How many records the gateway has. */
  received: number;
  /** Records that the gateway has, but not as the device stored them. Must be 0. */
  receivedWrong: number;
  sending: SendStatus;
  /** Seconds that the device was transmitting in the last hour. */
  airtime: number;
  batteryLow: boolean;
  /** The last message of the logger, as anyone nearby can receive it. */
  lastSent: Uint8Array | undefined;
  /** What happened to the last message that someone else sent to the gateway. */
  intrusion: { kind: Intrusion; result: IntrusionResult } | undefined;
}

/** The cool box, the simulated hardware, the gateway, and the device while it has power. */
export class Station {
  readonly #modules: Modules;
  readonly #random: () => number;
  readonly #hardware: Hardware;
  readonly #gateway: Gateway;
  #device: Device | undefined;
  /** The real temperatures, which only a simulation knows. */
  #load = 0;
  #air = 0;
  /** Minutes since the first start. The radio needs them, because its hour goes on between trips. */
  #clock = 0;
  #confirmed: Reading[] = [];
  #unfinished: Reading | undefined;
  /** The power is off, and the last slot holds the half that was written. */
  #halfShown = false;
  #state: Snapshot;

  constructor(modules: Modules, random: () => number = Math.random) {
    this.#modules = modules;
    this.#random = random;
    this.#hardware = new Hardware(modules, SECTORS, this.#pick(2 ** 31));
    this.#hardware.setLoadError(0.55, 0.004, 0.0002);
    this.#gateway = new Gateway(modules, this.#hardware);
    const device = new Device(modules, this.#hardware);
    this.#device = device;
    // A new key for every visit. On real boards this goes over their USB cables.
    const key = crypto.getRandomValues(new Uint8Array(32));
    device.pair(key);
    this.#gateway.pair(key);
    device.seeLid(false);
    device.startTrip(Profile.cold, FIRST_START);
    this.#pack(Profile.cold, FIRST_CHOICE);
    this.#state = {
      ...this.#newTrip(device, FIRST_CHOICE),
      lidOpen: false,
      unplugged: false,
      shorted: false,
      lostEver: 0,
      calibration: undefined,
      calibrationFailed: false,
      outOfReach: false,
      airtime: 0,
      modelDamaged: false,
      batteryLow: false,
      lastSent: undefined,
      intrusion: undefined,
    };
  }

  #pack(profile: Profile, choice: Choice): void {
    const packing = packingFor(profile, choice);
    this.#hardware.packBox(packing);
    this.#load = packing.load;
    this.#air = outsideAir(0);
  }

  /** The part of the state that starts again with every trip. */
  #newTrip(
    device: Device,
    packed: Choice,
  ): Omit<
    Snapshot,
    | "lidOpen"
    | "unplugged"
    | "shorted"
    | "lostEver"
    | "calibration"
    | "calibrationFailed"
    | "outOfReach"
    | "airtime"
    | "modelDamaged"
    | "batteryLow"
    | "lastSent"
    | "intrusion"
  > {
    if (!device.trip) throw new Error("The device has no trip");
    return {
      trip: device.trip,
      startRefused: false,
      signals: device.signals,
      forecast: undefined,
      warning: Warning.none,
      minute: 0,
      powered: true,
      full: false,
      records: [],
      slots: [],
      capacity: device.summary.capacity,
      outages: [],
      lastRestart: undefined,
      realLoad: undefined,
      frozen: this.#hardware.frozen,
      packed,
      received: 0,
      receivedWrong: 0,
      sending: SendStatus.upToDate,
    };
  }

  get #seconds(): number {
    return FIRST_START + this.#clock * 60;
  }

  get snapshot(): Snapshot {
    return this.#state;
  }

  #pick(below: number): number {
    return Math.floor(this.#random() * below);
  }

  /** One minute passes. With power, the device measures, stores and sends one reading. */
  step(): void {
    const minute = this.#state.minute + 1;
    this.#clock++;
    this.#air = outsideAir(minute);
    this.#load = this.#hardware.boxMinute(this.#air, this.#state.lidOpen);
    this.#hardware.setMinute(this.#clock);
    this.#state = {
      ...this.#state,
      minute,
      airtime: this.#hardware.airtime,
      frozen: this.#hardware.frozen,
    };
    if (!this.#device) return;
    if (!this.#state.full) this.#record(this.#device);
    // Still the same device, unless the power just failed.
    // The device keeps looking at the lid between two readings.
    this.#device?.seeLid(this.#state.lidOpen);
    if (this.#device) this.#send(this.#device);
    if (this.#device) this.#lookAhead(this.#device);
  }

  #record(device: Device): void {
    this.#hardware.setTemperatures(this.#load, this.#air);
    const reading = device.measure(this.#seconds);
    try {
      device.store();
    } catch (error) {
      if (!(error instanceof PowerCut)) throw error;
      this.#unfinished = reading;
      this.#powerOff();
      return;
    }
    this.#confirmed.push(reading);
    const { records, free } = device.summary;
    this.#state = {
      ...this.#state,
      records: [...this.#state.records, { ...reading, sequence: records - 1 }],
      slots: [...this.#state.slots, "record"],
      full: free === 0,
      realLoad: Math.round(this.#load * 100),
      signals: device.signals,
    };
  }

  #send(device: Device): void {
    let sending;
    try {
      sending = device.send();
    } catch (error) {
      // The first message after a start writes to flash too.
      if (!(error instanceof PowerCut)) throw error;
      this.#powerOff();
      return;
    }
    const received = this.received ? this.#gateway.received : [];
    this.#state = {
      ...this.#state,
      sending,
      received: received.length,
      receivedWrong: countWrong(this.#confirmed, received),
      lastSent: this.#hardware.lastSent,
      airtime: this.#hardware.airtime,
    };
  }

  /** The last thing in every minute, so that nothing else waits for the AI model. */
  #lookAhead(device: Device): void {
    this.#state = {
      ...this.#state,
      forecast: device.lookAhead(),
      warning: device.warning,
      signals: device.signals,
    };
  }

  #powerOff(): void {
    this.#device = undefined;
    this.#state = {
      ...this.#state,
      powered: false,
      signals: undefined,
      forecast: undefined,
      warning: Warning.none,
      outages: [...this.#state.outages, { from: this.#state.minute, to: undefined }],
    };
  }

  /** Holds the load probe next to a perfect reference at three temperatures. */
  calibrate(): void {
    const device = this.#device;
    if (!device) return;
    const done =
      REFERENCES.every((reference, index) => {
        this.#hardware.setTemperatures(reference / 100, this.#air);
        return device.measurePoint(index, reference);
      }) && device.storeCalibration(this.#seconds);
    this.#state = {
      ...this.#state,
      calibration: device.calibration,
      calibrationFailed: !done,
    };
  }

  /** The trip as the gateway has it, for the report. Undefined until something has arrived. */
  get received(): TripBytes | undefined {
    const { bytes } = this.#gateway;
    // The device reports a new trip by radio, so the gateway can still be on the last one.
    const number = bytes && new DataView(bytes.trip.buffer).getUint32(4, true);
    return number === this.#state.trip.number ? bytes : undefined;
  }

  /** Seconds since 1970, in the time of the simulation. */
  get now(): number {
    return this.#seconds;
  }

  /** Starts the next trip with a newly packed box. The device refuses if that loses records. */
  startTrip(profile: Profile, choice: Choice = FIRST_CHOICE): void {
    const device = this.#device;
    if (!device) return;
    if (!device.startTrip(profile, this.#seconds)) {
      this.#state = { ...this.#state, startRefused: true };
      return;
    }
    this.#pack(profile, choice);
    this.#confirmed = [];
    this.#state = { ...this.#state, ...this.#newTrip(device, choice), lidOpen: false };
    this.setLidOpen(false);
  }

  /** Someone presses the button on the device. */
  silence(): void {
    this.#device?.acknowledge();
    this.#state = { ...this.#state, signals: this.#device?.signals };
  }

  /** The power fails during the next write, at a random byte. That is the worst moment. */
  cutPower(): void {
    if (!this.#device) return;
    this.#hardware.cutPowerAfter(this.#pick(RECORD_BYTES + 1));
    this.step();
    // The page shows a half-written record at once. The device finds it when it starts again.
    if (this.#unfinished && this.#endsHalfWritten()) {
      this.#halfShown = true;
      this.#state = { ...this.#state, slots: [...this.#state.slots, "torn"] };
    }
    // A full memory gets no more writes, so nothing was cut halfway.
    if (this.#device) this.#powerOff();
  }

  /** Looks at the flash with a spare device. Reading changes nothing in it. */
  #endsHalfWritten(): boolean {
    this.#hardware.restorePower();
    const spare = new Device(this.#modules, this.#hardware);
    const found = spare.readAll().length;
    const { capacity, free } = spare.summary;
    return capacity - free > this.#state.slots.length && found === this.#confirmed.length;
  }

  /** Starts a new device that knows nothing, and lets it find the records in flash. */
  switchOn(): void {
    if (this.#device) return;
    this.#hardware.restorePower();
    const device = new Device(this.#modules, this.#hardware);
    this.#device = device;
    device.seeLid(this.#state.lidOpen);
    if (this.#state.modelDamaged) device.loadModel(true);
    const records = device.readAll();
    const check = checkRestart(this.#confirmed, records, this.#unfinished);
    if (check.keptUnfinished && this.#unfinished) this.#confirmed.push(this.#unfinished);
    this.#unfinished = undefined;

    const { capacity, free } = device.summary;
    // What the device finds decides, also about the half that was already shown.
    const slots = this.#state.slots.slice(0, this.#halfShown ? -1 : undefined);
    this.#halfShown = false;
    const skippedHalf = capacity - free > slots.length && !check.keptUnfinished;
    if (check.keptUnfinished) slots.push("record");
    if (skippedHalf) slots.push("torn");
    this.#state = {
      ...this.#state,
      powered: true,
      signals: device.signals,
      full: free === 0,
      records,
      slots,
      outages: this.#state.outages.map(({ from, to }) => ({
        from,
        to: to ?? this.#state.minute,
      })),
      lastRestart: { ...check, skippedHalf },
      lostEver: this.#state.lostEver + check.lost,
      calibration: device.calibration,
    };
  }

  setModelDamaged(modelDamaged: boolean): void {
    this.#device?.loadModel(modelDamaged);
    this.#state = { ...this.#state, modelDamaged, signals: this.#device?.signals };
  }
  setLidOpen(lidOpen: boolean): void {
    this.#device?.seeLid(lidOpen);
    this.#state = { ...this.#state, lidOpen, signals: this.#device?.signals };
  }
  setBatteryLow(batteryLow: boolean): void {
    this.#hardware.batteryMillivolts = batteryLow ? LOW_BATTERY : GOOD_BATTERY;
    this.#state = { ...this.#state, batteryLow };
  }
  /** Someone who recorded the last message sends it again, perhaps with one changed bit. */
  intrude(kind: Intrusion): void {
    const original = this.#hardware.lastSent;
    if (!original) return;
    const message = original.slice();
    if (kind === "changed") {
      const place = message.length - 1 - this.#pick(message.length - 9);
      const bytes = new DataView(message.buffer);
      bytes.setUint8(place, bytes.getUint8(place) ^ (1 << this.#pick(8)));
      // With the highest number, or it would be refused as an old message.
      bytes.setUint32(5, 0xffffffff, true);
    }
    this.#hardware.intrude(message);
    let result: IntrusionResult = "refused";
    if (this.#gateway.listen()) {
      const late = kind === "repeated" && this.#gateway.heard !== original;
      result = late ? "late" : "accepted";
      if (late) this.#gateway.heard = original;
    }
    this.#state = { ...this.#state, intrusion: { kind, result } };
  }
  setUnplugged(unplugged: boolean): void {
    this.#hardware.setLoadPlugged(!unplugged);
    this.#state = { ...this.#state, unplugged };
  }
  setOutOfReach(outOfReach: boolean): void {
    this.#hardware.setInReach(!outOfReach);
    this.#state = { ...this.#state, outOfReach };
  }
  setShorted(shorted: boolean): void {
    this.#hardware.setShorted(shorted);
    this.#state = { ...this.#state, shorted };
  }
}
