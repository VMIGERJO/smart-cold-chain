import { newBox, nextMinute } from "./box.ts";
import { checkRestart, countWrong, type RestartCheck } from "./check.ts";
import { Device, Gateway, Hardware, type Modules, PowerCut } from "./hardware.ts";
import { type Calibration, type Reading, SendStatus, type StoredRecord } from "./types.ts";

/** 16 sectors hold 1,024 records. The planned board has 64 times more. */
const SECTORS = 16;
const RECORD_BYTES = 64;
/** Hundredths of a degree. The corners and the middle of the range of CC-01. */
const REFERENCES = [-1000, 2000, 5000];

export type Slot = "record" | "torn";

export interface Restart extends RestartCheck {
  /** The unfinished write left half a record behind, which the device skipped. */
  skippedHalf: boolean;
}

/** What the page shows. A new object after every change. */
export interface Snapshot {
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
}

/** The cool box, the simulated hardware, the gateway, and the device while it has power. */
export class Station {
  readonly #modules: Modules;
  readonly #random: () => number;
  readonly #hardware: Hardware;
  readonly #gateway: Gateway;
  #device: Device | undefined;
  #box = newBox();
  #confirmed: Reading[] = [];
  #unfinished: Reading | undefined;
  #state: Snapshot;

  constructor(modules: Modules, random: () => number = Math.random) {
    this.#modules = modules;
    this.#random = random;
    this.#hardware = new Hardware(modules, SECTORS, this.#pick(2 ** 31));
    this.#hardware.setLoadError(0.55, 0.004, 0.0002);
    this.#gateway = new Gateway(modules, this.#hardware);
    this.#device = new Device(modules, this.#hardware);
    this.#state = {
      minute: 0,
      powered: true,
      full: false,
      lidOpen: false,
      unplugged: false,
      shorted: false,
      records: [],
      slots: [],
      capacity: this.#device.summary.capacity,
      outages: [],
      lastRestart: undefined,
      lostEver: 0,
      realLoad: undefined,
      calibration: undefined,
      calibrationFailed: false,
      outOfReach: false,
      received: 0,
      receivedWrong: 0,
      sending: SendStatus.upToDate,
      airtime: 0,
    };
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
    this.#box = nextMinute(this.#box, minute, this.#state.lidOpen);
    this.#hardware.setMinute(minute);
    this.#state = { ...this.#state, minute, airtime: this.#hardware.airtime };
    if (!this.#device) return;
    if (!this.#state.full) this.#record(this.#device, minute);
    // Still the same device, unless the power just failed.
    if (this.#device) this.#send(this.#device);
  }

  #record(device: Device, minute: number): void {
    this.#hardware.setTemperatures(this.#box.load, this.#box.air);
    const reading = device.measure(minute * 60);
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
      realLoad: Math.round(this.#box.load * 100),
    };
  }

  #send(device: Device): void {
    const sending = device.send();
    const { received } = this.#gateway;
    this.#state = {
      ...this.#state,
      sending,
      received: received.length,
      receivedWrong: countWrong(this.#confirmed, received),
      airtime: this.#hardware.airtime,
    };
  }

  #powerOff(): void {
    this.#device = undefined;
    this.#state = {
      ...this.#state,
      powered: false,
      outages: [...this.#state.outages, { from: this.#state.minute, to: undefined }],
    };
  }

  /** Holds the load probe next to a perfect reference at three temperatures. */
  calibrate(): void {
    const device = this.#device;
    if (!device) return;
    const done =
      REFERENCES.every((reference, index) => {
        this.#hardware.setTemperatures(reference / 100, this.#box.air);
        return device.measurePoint(index, reference);
      }) && device.storeCalibration(this.#state.minute * 60);
    this.#state = {
      ...this.#state,
      calibration: device.calibration,
      calibrationFailed: !done,
    };
  }

  /** The power fails during the next write, at a random byte. That is the worst moment. */
  cutPower(): void {
    if (!this.#device) return;
    this.#hardware.cutPowerAfter(this.#pick(RECORD_BYTES + 1));
    this.step();
    // A full memory gets no more writes, so nothing was cut halfway.
    if (this.#device) this.#powerOff();
  }

  /** Starts a new device that knows nothing, and lets it find the records in flash. */
  switchOn(): void {
    if (this.#device) return;
    this.#hardware.restorePower();
    const device = new Device(this.#modules, this.#hardware);
    this.#device = device;
    const records = device.readAll();
    const check = checkRestart(this.#confirmed, records, this.#unfinished);
    if (check.keptUnfinished && this.#unfinished) this.#confirmed.push(this.#unfinished);
    this.#unfinished = undefined;

    const { capacity, free } = device.summary;
    const slots = [...this.#state.slots];
    const skippedHalf = capacity - free > slots.length && !check.keptUnfinished;
    if (check.keptUnfinished) slots.push("record");
    if (skippedHalf) slots.push("torn");
    this.#state = {
      ...this.#state,
      powered: true,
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

  setLidOpen(lidOpen: boolean): void {
    this.#state = { ...this.#state, lidOpen };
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
