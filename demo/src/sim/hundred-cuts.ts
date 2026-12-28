import { Device, Hardware, type Modules, PowerCut } from "./hardware.ts";
import { checkRestart } from "./check.ts";
import { Profile, type Reading } from "./types.ts";

const SECTORS = 64;
const RECORD_BYTES = 64;

export interface CutProgress {
  cuts: number;
  confirmed: number;
  lost: number;
  halfWrites: number;
  illegalWrites: number;
}

/** One device after another on the same flash, each stopped at a random byte. */
export function* cutPowerAtRandom(
  modules: Modules,
  cuts: number,
  random: () => number = Math.random,
): Generator<CutProgress, undefined> {
  const hardware = new Hardware(modules, SECTORS, Math.floor(random() * 2 ** 31));
  const confirmed: Reading[] = [];
  let lost = 0;
  let minute = 0;

  let device = new Device(modules, hardware);
  device.startTrip(Profile.cold, 0);
  for (let cut = 1; cut <= cuts; cut++) {
    // Somewhere in the next 20 records.
    hardware.cutPowerAfter(Math.floor(random() * 20 * RECORD_BYTES));
    let unfinished: Reading | undefined;
    while (!unfinished) {
      minute++;
      hardware.setTemperatures(random() * 60 - 10, random() * 60 - 10);
      const reading = device.measure(minute * 60);
      try {
        device.store();
        confirmed.push(reading);
      } catch (error) {
        if (!(error instanceof PowerCut)) throw error;
        unfinished = reading;
      }
    }
    hardware.restorePower();
    device = new Device(modules, hardware);
    const check = checkRestart(confirmed, device.readAll(), unfinished);
    if (check.keptUnfinished) confirmed.push(unfinished);
    lost += check.lost;
    yield {
      cuts: cut,
      confirmed: confirmed.length,
      lost,
      halfWrites: device.summary.torn,
      illegalWrites: hardware.illegalWrites,
    };
  }
  return undefined;
}
