import { newBox, nextMinute } from "./box.ts";
import { checkRestart, type RestartCheck } from "./check.ts";
import { Device, Hardware, type Modules, PowerCut } from "./hardware.ts";
import type { Calibration, Reading, StoredRecord } from "./types.ts";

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
}

/** The cool box, the simulated hardware, and the device while it has power. */
export class Station {
  readonly #modules: Modules;
  readonly #random: () => number;
  readonly #hardware: Hardware;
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
    };
  }

  get snapshot(): Snapshot {
    return this.#state;
  }

  #pick(below: number): number {
    return Math.floor(this.#random() * below);
  }

  /** One minute passes. With power, the device measures and stores one reading. */
  step(): void {
    const minute = this.#state.minute + 1;
    this.#box = nextMinute(this.#box, minute, this.#state.lidOpen);
    this.#state = { ...this.#state, minute };
    if (!this.#device || this.#state.full) return;

    this.#hardware.setTemperatures(this.#box.load, this.#box.air);
    const reading = this.#device.measure(minute * 60);
    try {
      this.#device.store();
    } catch (error) {
      if (!(error instanceof PowerCut)) throw error;
      this.#unfinished = reading;
      this.#powerOff();
      return;
    }
    this.#confirmed.push(reading);
    const { records, free } = this.#device.summary;
    this.#state = {
      ...this.#state,
      records: [...this.#state.records, { ...reading, sequence: records - 1 }],
      slots: [...this.#state.slots, "record"],
      full: free === 0,
      realLoad: Math.round(this.#box.load * 100),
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
  setShorted(shorted: boolean): void {
    this.#hardware.setShorted(shorted);
    this.#state = { ...this.#state, shorted };
  }
}
