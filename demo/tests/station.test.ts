import { describe, expect, it } from "vitest";
import { checkRestart } from "../src/sim/check.ts";
import { cutPowerAtRandom } from "../src/sim/hundred-cuts.ts";
import { Station } from "../src/sim/station.ts";
import type { Reading } from "../src/sim/types.ts";
import { modules, seeded } from "./modules.ts";

const run = (station: Station, minutes: number): void => {
  for (let i = 0; i < minutes; i++) station.step();
};

describe("the demo runs the compiled device code", () => {
  it("CC-06 stores what the probes measure", () => {
    const station = new Station(modules, seeded(1));
    run(station, 30);
    const { records } = station.snapshot;
    expect(records).toHaveLength(30);
    expect(records.map((record) => record.sequence)).toEqual([...Array(30).keys()]);
    expect(records.every((r) => r.loadStatus === 0 && r.airStatus === 0)).toBe(true);
    expect(records[0]!.load).toBeGreaterThan(340);
    expect(records[29]!.load).toBeGreaterThan(records[0]!.load);
  });

  it("CC-06 stores the reason when a probe fails", () => {
    const station = new Station(modules, seeded(1));
    station.setUnplugged(true);
    run(station, 1);
    station.setUnplugged(false);
    run(station, 1);
    station.setShorted(true);
    run(station, 1);
    station.setShorted(false);
    run(station, 1);
    const states = station.snapshot.records.map((r) => [r.loadStatus, r.airStatus]);
    expect(states).toEqual([
      [1, 0],
      [0, 0],
      [1, 1],
      [0, 0],
    ]);
  });

  it("warms up faster with the lid open", () => {
    const closed = new Station(modules, seeded(1));
    const open = new Station(modules, seeded(1));
    open.setLidOpen(true);
    run(closed, 60);
    run(open, 60);
    expect(open.snapshot.records[59]!.load).toBeGreaterThan(
      closed.snapshot.records[59]!.load + 300,
    );
  });
});

describe("calibration", () => {
  /** How far the last stored load temperature is from the real one, in hundredths. */
  const off = (station: Station): number => {
    const { records, realLoad } = station.snapshot;
    return records.at(-1)!.load - realLoad!;
  };

  it("CC-01 corrects a probe that is half a degree off", () => {
    const station = new Station(modules, seeded(1));
    run(station, 1);
    expect(off(station)).toBeGreaterThan(50);
    station.calibrate();
    expect(station.snapshot.calibrationFailed).toBe(false);
    expect(station.snapshot.calibration?.points.map((p) => p.reference)).toEqual([
      -1000, 2000, 5000,
    ]);
    for (let minute = 0; minute < 600; minute++) {
      station.step();
      expect(Math.abs(off(station))).toBeLessThan(15);
    }
  });

  it("CC-06 stores with each reading whether it was corrected", () => {
    const station = new Station(modules, seeded(1));
    run(station, 1);
    station.calibrate();
    run(station, 1);
    station.calibrate();
    run(station, 1);
    station.cutPower();
    station.switchOn();
    const { records } = station.snapshot;
    expect(records.slice(0, 3).map((r) => r.loadCalibration)).toEqual([0, 1, 2]);
  });

  it("CC-05 keeps the calibration through power cuts", () => {
    for (let seed = 0; seed < 50; seed++) {
      const station = new Station(modules, seeded(seed));
      run(station, 1);
      station.calibrate();
      const before = station.snapshot.calibration;
      station.cutPower();
      station.switchOn();
      expect(station.snapshot.calibration).toEqual(before);
      run(station, 1);
      expect(Math.abs(off(station))).toBeLessThan(15);
    }
  });

  it("CC-06 does not calibrate with a failing probe", () => {
    const station = new Station(modules, seeded(1));
    run(station, 1);
    station.setUnplugged(true);
    station.calibrate();
    expect(station.snapshot).toMatchObject({ calibrationFailed: true, calibration: undefined });
    station.setUnplugged(false);
    station.calibrate();
    expect(station.snapshot).toMatchObject({ calibrationFailed: false });
    expect(station.snapshot.calibration?.number).toBe(1);
  });
});

describe("power cuts", () => {
  it("CC-05 a cut keeps every confirmed record, at many random moments", () => {
    const outcomes = new Set<string>();
    for (let seed = 0; seed < 200; seed++) {
      const station = new Station(modules, seeded(seed));
      run(station, 5);
      station.cutPower();
      expect(station.snapshot.powered).toBe(false);
      run(station, 3);
      expect(station.snapshot.records).toHaveLength(5);
      station.switchOn();
      const { lastRestart, records, slots, outages } = station.snapshot;
      expect(lastRestart).toMatchObject({ confirmed: 5, lost: 0 });
      expect(outages).toEqual([{ from: 6, to: 9 }]);
      expect(slots.filter((slot) => slot === "record")).toHaveLength(records.length);
      outcomes.add(`${lastRestart!.keptUnfinished} ${lastRestart!.skippedHalf}`);
      run(station, 5);
      expect(station.snapshot.records.map((r) => r.sequence)).toEqual([
        ...Array(records.length + 5).keys(),
      ]);
      station.cutPower();
      station.switchOn();
      expect(station.snapshot.lostEver).toBe(0);
    }
    // Half a record was skipped, and a whole one was kept.
    expect(outcomes).toContain("false true");
    expect(outcomes).toContain("true false");
  });

  it("CC-05 a full memory refuses new records and keeps the old ones", () => {
    const station = new Station(modules, seeded(3));
    run(station, 1100);
    expect(station.snapshot.full).toBe(true);
    expect(station.snapshot.records).toHaveLength(station.snapshot.capacity);
    station.cutPower();
    station.switchOn();
    expect(station.snapshot).toMatchObject({ full: true, powered: true, lostEver: 0 });
    expect(station.snapshot.records).toHaveLength(station.snapshot.capacity);
  });

  it("CC-05 a hundred random cuts lose nothing", () => {
    for (let seed = 0; seed < 5; seed++) {
      const last = [...cutPowerAtRandom(modules, 100, seeded(seed))].at(-1);
      expect(last).toMatchObject({ cuts: 100, lost: 0, illegalWrites: 0 });
      expect(last!.confirmed).toBeGreaterThan(500);
      expect(last!.halfWrites).toBeGreaterThan(50);
    }
  });
});

describe("the check itself", () => {
  const reading = (n: number): Reading => ({
    seconds: n,
    load: n,
    loadStatus: 0,
    loadCalibration: 0,
    air: 0,
    airStatus: 0,
  });
  const record = (n: number): Reading & { sequence: number } => ({
    ...reading(n),
    sequence: n,
  });

  it("counts a missing and a changed record as lost", () => {
    const confirmed = [reading(0), reading(1), reading(2)];
    expect(checkRestart(confirmed, [record(0), record(1)], undefined).lost).toBe(1);
    const changed = [record(0), { ...record(1), load: 99 }, record(2)];
    expect(checkRestart(confirmed, changed, undefined).lost).toBe(1);
  });

  it("refuses a record that nobody wrote", () => {
    expect(() => checkRestart([reading(0)], [record(0), record(1)], undefined)).toThrow();
  });
});
