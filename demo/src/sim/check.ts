import type { Reading, StoredRecord } from "./types.ts";

export interface RestartCheck {
  confirmed: number;
  /** Confirmed readings that are missing or changed after the restart. Must be 0. */
  lost: number;
  /** The reading that was being written had already arrived whole. */
  keptUnfinished: boolean;
}

const same = (a: Reading, b: Reading): boolean =>
  a.seconds === b.seconds &&
  a.load === b.load &&
  a.loadStatus === b.loadStatus &&
  a.loadCalibration === b.loadCalibration &&
  a.air === b.air &&
  a.airStatus === b.airStatus &&
  a.alarm === b.alarm &&
  a.lid === b.lid &&
  a.battery === b.battery;

/** Readings that the gateway has, but not as the device stored them. Must be 0. */
export const countWrong = (
  confirmed: readonly Reading[],
  received: readonly StoredRecord[],
): number =>
  received.filter((record, index) => {
    const reading = confirmed[index];
    return !reading || record.sequence !== index || !same(reading, record);
  }).length;

/** Compares what was confirmed before a power cut with what the device reads back after it. */
export function checkRestart(
  confirmed: readonly Reading[],
  found: readonly StoredRecord[],
  unfinished: Reading | undefined,
): RestartCheck {
  const lost = confirmed.filter((reading, index) => {
    const record = found[index];
    return !record || record.sequence !== index || !same(reading, record);
  }).length;
  const extra = found.slice(confirmed.length);
  const [first] = extra;
  const keptUnfinished =
    extra.length === 1 && !!first && !!unfinished && same(first, unfinished);
  if (extra.length > 0 && !keptUnfinished) {
    throw new Error("The memory holds records that were never written");
  }
  return { confirmed: confirmed.length, lost, keptUnfinished };
}
