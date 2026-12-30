import { describe, expect, it } from "vitest";
import { Packs } from "../src/sim/box.ts";
import { checkRestart, countWrong } from "../src/sim/check.ts";
import { cutPowerAtRandom } from "../src/sim/hundred-cuts.ts";
import { Station } from "../src/sim/station.ts";
import {
  Alarm,
  Lid,
  Profile,
  type Reading,
  SCREEN,
  SendStatus,
  Warning,
} from "../src/sim/types.ts";
import { alarmState } from "../src/views/format.ts";
import { rowStart, withoutTemperature } from "../src/views/Memory.tsx";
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

  it("keeps the box cool until the ice has melted", () => {
    const station = new Station(modules, seeded(1));
    expect(station.snapshot.frozen).toBe(1);
    run(station, 300);
    expect(station.snapshot.frozen).toBeLessThan(0.8);
    expect(station.snapshot.signals?.light).toBe(false);
    run(station, 700);
    expect(station.snapshot.frozen).toBe(0);
    expect(station.snapshot.records.at(-1)).toMatchObject({ alarm: Alarm.tooWarm });
  });

  it("gets too cold with packs straight from the freezer", () => {
    const station = new Station(modules, seeded(1));
    run(station, 5);
    station.startTrip(Profile.cold, { loadKg: 1, packs: Packs.freezer });
    expect(station.snapshot.packed).toEqual({ loadKg: 1, packs: Packs.freezer });
    run(station, 240);
    expect(station.snapshot.records.some((r) => r.alarm === Alarm.tooCold)).toBe(true);
  });

  it.each([Packs.none, Packs.two, Packs.four, Packs.freezer])(
    "keeps a load at room temperature with packs %i",
    (packs) => {
      const station = new Station(modules, seeded(1));
      run(station, 5);
      station.startTrip(Profile.platelets, { loadKg: 8, packs });
      expect(station.snapshot.frozen).toBe(0);
      run(station, 240);
      expect(station.snapshot.signals?.light).toBe(false);
    },
  );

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

  it.each([0, 1, 2, 3, 4])("CC-05 a hundred random cuts lose nothing, sequence %i", (seed) => {
    const last = [...cutPowerAtRandom(modules, 100, seeded(seed))].at(-1);
    expect(last).toMatchObject({ cuts: 100, lost: 0, illegalWrites: 0 });
    expect(last!.confirmed).toBeGreaterThan(500);
    expect(last!.halfWrites).toBeGreaterThan(50);
  });
});

describe("the memory drawing", () => {
  it("CC-05 shows a half-written record from the moment of the cut", () => {
    let halves = 0;
    for (let seed = 0; seed < 200; seed++) {
      const station = new Station(modules, seeded(seed));
      run(station, 5);
      station.cutPower();
      run(station, 3);
      const during = station.snapshot.slots;
      station.switchOn();
      const { slots, lastRestart } = station.snapshot;
      expect(during.includes("torn")).toBe(lastRestart!.skippedHalf);
      if (!lastRestart!.skippedHalf) continue;
      halves++;
      expect(during).toEqual(slots);
      expect(slots.indexOf("torn")).toBe(5);
    }
    expect(halves).toBeGreaterThan(150);
  });

  it("DEMO-09 the row in the logger holds the newest slot, and stays until it is full", () => {
    expect([0, 1, 8, 9, 16, 1024].map((used) => rowStart(used, 8))).toEqual([
      0, 0, 0, 8, 8, 1016,
    ]);
  });

  it("CC-06 marks whole records without a temperature, also after a half-written one", () => {
    const seed = [...Array(20).keys()].find((n) => {
      const station = new Station(modules, seeded(n));
      run(station, 3);
      station.cutPower();
      station.switchOn();
      return station.snapshot.slots.includes("torn");
    })!;
    const station = new Station(modules, seeded(seed));
    run(station, 3);
    station.cutPower();
    station.switchOn();
    station.setUnplugged(true);
    run(station, 2);
    station.setUnplugged(false);
    run(station, 1);
    const { slots, records } = station.snapshot;
    expect(slots.indexOf("torn")).toBe(3);
    expect(slots).toHaveLength(7);
    expect(withoutTemperature(slots, records)).toEqual([4, 5]);
  });
});

describe("radio link", () => {
  it("CC-05 sends every reading in the minute it was stored", () => {
    const station = new Station(modules, seeded(1));
    // In the first minute there is only airtime to ask how far the gateway is.
    station.step();
    expect(station.snapshot).toMatchObject({ received: 0, sending: SendStatus.noAirtime });
    for (let minute = 2; minute <= 120; minute++) {
      station.step();
      expect(station.snapshot).toMatchObject({ received: minute, receivedWrong: 0 });
    }
    expect(station.snapshot.airtime).toBeGreaterThan(5);
    expect(station.snapshot.airtime).toBeLessThan(36);
  });

  it("CC-05 CC-09 leaves no gap after an hour out of reach", () => {
    const station = new Station(modules, seeded(1));
    run(station, 60);
    station.setOutOfReach(true);
    run(station, 60);
    expect(station.snapshot).toMatchObject({ received: 60, sending: SendStatus.noAnswer });
    station.setOutOfReach(false);
    run(station, 1);
    expect(station.snapshot).toMatchObject({ received: 121, receivedWrong: 0 });
    expect(station.snapshot.records).toHaveLength(121);
  });

  it("CC-09 spreads out what waits after a long outage", () => {
    const station = new Station(modules, seeded(1));
    station.setOutOfReach(true);
    run(station, 600);
    station.setOutOfReach(false);
    run(station, 1);
    expect(station.snapshot.sending).toBe(SendStatus.noAirtime);
    expect(station.snapshot.received).toBeLessThan(200);
    for (let minute = 0; minute < 200; minute++) {
      station.step();
      expect(station.snapshot.airtime).toBeLessThanOrEqual(36);
    }
    expect(station.snapshot).toMatchObject({ received: 801, receivedWrong: 0 });
  });

  it("CC-05 catches up after a power cut out of reach", () => {
    for (let seed = 0; seed < 20; seed++) {
      const station = new Station(modules, seeded(seed));
      run(station, 10);
      station.setOutOfReach(true);
      run(station, 10);
      station.cutPower();
      run(station, 5);
      station.switchOn();
      station.setOutOfReach(false);
      run(station, 10);
      const { received, receivedWrong, records } = station.snapshot;
      expect(received).toBe(records.length);
      expect(receivedWrong).toBe(0);
    }
  });

  it("CC-05 sends the rest when the memory is full", () => {
    const station = new Station(modules, seeded(1));
    station.setOutOfReach(true);
    run(station, 1100);
    expect(station.snapshot).toMatchObject({ full: true, received: 0 });
    station.setOutOfReach(false);
    run(station, 400);
    expect(station.snapshot).toMatchObject({ received: 1024, receivedWrong: 0 });
  });
});

describe("lid and battery", () => {
  it("CC-06 stores whether the lid was open", () => {
    const station = new Station(modules, seeded(1));
    run(station, 2);
    station.setLidOpen(true);
    run(station, 1);
    station.setLidOpen(false);
    run(station, 1);
    station.setLidOpen(true);
    station.setLidOpen(false); // between two readings
    run(station, 2);
    expect(station.snapshot.records.map((r) => r.lid)).toEqual([
      Lid.closed,
      Lid.closed,
      Lid.opened,
      Lid.opened,
      Lid.opened,
      Lid.closed,
    ]);
  });

  it("CC-04 warns after three low readings, without sound", () => {
    const station = new Station(modules, seeded(1));
    station.setBatteryLow(true);
    run(station, 2);
    expect(station.snapshot.signals?.text).not.toBe("LOW BATTERY");
    run(station, 1);
    expect(station.snapshot.signals).toMatchObject({ text: "LOW BATTERY", sound: false });
    expect(station.snapshot.records.at(-1)?.battery).toBe(4200);
    station.setBatteryLow(false);
    run(station, 1);
    expect(station.snapshot.signals?.text).not.toBe("LOW BATTERY");
  });
});

describe("a stranger with a radio", () => {
  it("CC-05 gets nothing accepted", () => {
    const station = new Station(modules, seeded(1));
    station.intrude("repeated"); // nothing was sent yet
    expect(station.snapshot.intrusion).toBeUndefined();
    for (let minute = 1; minute <= 40; minute++) {
      station.step();
      for (const kind of ["repeated", "changed"] as const) {
        station.intrude(kind);
        expect(station.snapshot.intrusion).toEqual({ kind, result: "refused" });
      }
    }
    // The attempts did not disturb the logger either.
    expect(station.snapshot).toMatchObject({ received: 40, receivedWrong: 0 });
  });

  it("CC-05 can bring a message that never arrived, but only once", () => {
    const station = new Station(modules, seeded(1));
    for (let minute = 1; minute <= 10; minute++) station.step();
    station.setOutOfReach(true);
    // The last message arrived before the radio was blocked.
    station.intrude("repeated");
    expect(station.snapshot.intrusion?.result).toBe("refused");
    for (let minute = 1; minute <= 30; minute++) {
      const before = station.snapshot.lastSent;
      station.step();
      if (station.snapshot.lastSent === before) continue;
      const results = (["changed", "repeated", "repeated", "changed"] as const).map((kind) => {
        station.intrude(kind);
        return station.snapshot.intrusion?.result;
      });
      expect(results).toEqual(["refused", "late", "refused", "refused"]);
    }
    station.setOutOfReach(false);
    for (let minute = 1; minute <= 30; minute++) station.step();
    const { records, received, receivedWrong } = station.snapshot;
    expect(received).toBe(records.length);
    expect(receivedWrong).toBe(0);
    station.intrude("repeated");
    expect(station.snapshot.intrusion?.result).toBe("refused");
  });

  it("CC-05 never sees the same message number twice", () => {
    const station = new Station(modules, seeded(1));
    const seen = new Set<string>();
    for (let minute = 1; minute <= 60; minute++) {
      if (minute === 30) {
        station.cutPower();
        station.switchOn();
      }
      station.step();
      const sent = station.snapshot.lastSent!;
      seen.add(Buffer.from(sent.subarray(0, 9)).toString("hex"));
    }
    expect(seen.size).toBe(60);
  });
});

describe("trips and alarms", () => {
  const minutesUntilAlarm = (station: Station): number => {
    while (!station.snapshot.signals?.light) station.step();
    return station.snapshot.minute;
  };

  it("CC-08 CC-10 gives sound, light and text at the first reading outside the limits", () => {
    const station = new Station(modules, seeded(1));
    station.setLidOpen(true);
    const minute = minutesUntilAlarm(station);
    const { records, signals } = station.snapshot;
    expect(signals).toMatchObject({ sound: true, light: true, text: "TOO WARM" });
    expect(records.at(-1)).toMatchObject({ alarm: Alarm.tooWarm });
    expect(records.at(-1)!.load).toBeGreaterThan(800);
    expect(records[minute - 2]!.load).toBeLessThanOrEqual(800);
    station.silence();
    expect(station.snapshot.signals).toMatchObject({
      sound: false,
      light: true,
      text: "TOO WARM",
    });
  });

  it("CC-10 draws the display with the code of the logger", () => {
    const station = new Station(modules, seeded(5));
    const screen = (): Uint8Array => station.snapshot.signals?.screen ?? new Uint8Array();
    station.step();
    const calm = screen();
    expect(calm).toHaveLength((SCREEN.width / 8) * SCREEN.height);
    station.setLidOpen(true);
    while (!station.snapshot.signals?.light) station.step();
    // The first line, 30 dots high, says something else now.
    const banner = (SCREEN.width / 8) * 30;
    expect(screen().slice(0, banner)).not.toEqual(calm.slice(0, banner));
  });

  it("CC-10 rings the bell in the drawing until the buzzer is silenced", () => {
    const station = new Station(modules, seeded(1));
    expect(alarmState(station.snapshot.signals)).toBe("off");
    station.setLidOpen(true);
    minutesUntilAlarm(station);
    expect(alarmState(station.snapshot.signals)).toBe("ringing");
    station.silence();
    expect(alarmState(station.snapshot.signals)).toBe("silenced");
    station.cutPower();
    expect(alarmState(station.snapshot.signals)).toBe("off");
  });

  it("CC-07 warns before the alarm, and says so on the display", () => {
    const station = new Station(modules, seeded(1));
    run(station, 60);
    expect(station.snapshot.forecast).toHaveLength(4);
    expect(station.snapshot.warning).toBe(Warning.none);
    station.setLidOpen(true);
    while (station.snapshot.warning === Warning.none) station.step();
    expect(station.snapshot.warning).toBe(Warning.warmSoon);
    expect(station.snapshot.signals).toMatchObject({
      sound: false,
      light: false,
      text: "WARM SOON",
    });
    minutesUntilAlarm(station);
    expect(station.snapshot.warning).toBe(Warning.none);
  });

  it("CC-07 has a forecast again right after a power cut", () => {
    const station = new Station(modules, seeded(1));
    run(station, 60);
    station.cutPower();
    expect(station.snapshot.forecast).toBeUndefined();
    station.switchOn();
    run(station, 1);
    expect(station.snapshot.forecast).toHaveLength(4);
  });

  it("CC-08 gives the same alarm with a damaged model", () => {
    const [good, damaged] = [false, true].map((modelDamaged) => {
      const station = new Station(modules, seeded(1));
      station.setModelDamaged(modelDamaged);
      run(station, 10);
      expect(station.snapshot.forecast === undefined).toBe(modelDamaged);
      station.setLidOpen(true);
      const minutes = minutesUntilAlarm(station);
      expect(station.snapshot.signals).toMatchObject({
        sound: true,
        light: true,
        text: "TOO WARM",
      });
      return minutes;
    });
    expect(damaged).toBe(good);
  });

  it("CC-08 keeps refusing the damaged model after a restart, until it is repaired", () => {
    const station = new Station(modules, seeded(1));
    station.setModelDamaged(true);
    run(station, 10);
    station.cutPower();
    station.switchOn();
    run(station, 1);
    expect(station.snapshot.forecast).toBeUndefined();
    station.setModelDamaged(false);
    run(station, 1);
    expect(station.snapshot.forecast).toHaveLength(4);
  });

  it("CC-08 still gives an alarm out of reach, and after a power cut", () => {
    const station = new Station(modules, seeded(1));
    station.setOutOfReach(true);
    station.setLidOpen(true);
    minutesUntilAlarm(station);
    station.cutPower();
    expect(station.snapshot.signals).toBeUndefined();
    station.switchOn();
    expect(station.snapshot.signals).toMatchObject({ sound: true, text: "TOO WARM" });
  });

  it("CC-08 gives an alarm when the probe stops answering", () => {
    const station = new Station(modules, seeded(1));
    station.setUnplugged(true);
    run(station, 2);
    expect(station.snapshot.signals?.light).toBe(false);
    run(station, 1);
    expect(station.snapshot.signals).toMatchObject({ sound: true, text: "NO READING" });
  });

  it.each([
    [Profile.cold, 200, 800],
    [Profile.redCells, 200, 600],
    [Profile.platelets, 2000, 2400],
  ])("CC-02 starts a trip with the limits of profile %i", (profile, low, high) => {
    const station = new Station(modules, seeded(1));
    run(station, 10);
    station.startTrip(profile);
    expect(station.snapshot).toMatchObject({
      trip: { number: 2, profile, low, high },
      minute: 0,
      records: [],
      received: 0,
      startRefused: false,
    });
    run(station, 30);
    expect(station.snapshot).toMatchObject({ received: 30, receivedWrong: 0 });
    expect(station.snapshot.signals?.light).toBe(false);
    station.cutPower();
    station.switchOn();
    expect(station.snapshot).toMatchObject({ trip: { number: 2, profile }, lostEver: 0 });
  });

  it("CC-05 refuses a new trip while the gateway misses readings", () => {
    const station = new Station(modules, seeded(1));
    run(station, 10);
    station.setOutOfReach(true);
    run(station, 5);
    station.startTrip(Profile.redCells);
    expect(station.snapshot).toMatchObject({ startRefused: true, trip: { number: 1 } });
    expect(station.snapshot.records).toHaveLength(15);
    station.setOutOfReach(false);
    run(station, 2);
    station.startTrip(Profile.redCells);
    expect(station.snapshot).toMatchObject({ startRefused: false, trip: { number: 2 } });
  });

  it("empties a full memory with a new trip", () => {
    const station = new Station(modules, seeded(1));
    run(station, 1100);
    expect(station.snapshot.full).toBe(true);
    station.startTrip(Profile.cold);
    run(station, 5);
    expect(station.snapshot).toMatchObject({ full: false, received: 5, receivedWrong: 0 });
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
    alarm: 0,
    lid: 1,
    battery: 5150,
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

  it("counts what the gateway has wrong", () => {
    const confirmed = [reading(0), reading(1)];
    expect(countWrong(confirmed, [record(0)])).toBe(0);
    expect(countWrong(confirmed, [record(0), { ...record(1), load: 99 }])).toBe(1);
    expect(countWrong(confirmed, [record(1)])).toBe(1);
    expect(countWrong(confirmed, [record(0), record(1), record(2)])).toBe(1);
  });

  it("refuses a record that nobody wrote", () => {
    expect(() => checkRestart([reading(0)], [record(0), record(1)], undefined)).toThrow();
  });
});
