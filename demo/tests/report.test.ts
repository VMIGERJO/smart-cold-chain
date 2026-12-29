import { beforeAll, describe, expect, it } from "vitest";
import { type Office, openOffice } from "../src/report/office.ts";
import { tamper } from "../src/report/tamper.ts";
import { Station } from "../src/sim/station.ts";
import type { CheckResult, TripData } from "../src/views/trip-data.ts";
import { modules, seeded } from "./modules.ts";

const run = (station: Station, minutes: number): void => {
  for (let i = 0; i < minutes; i++) station.step();
};

const valid = (result: CheckResult): TripData => {
  if (!result.valid) throw new Error(result.reason);
  return result.trip;
};

describe("a report from the gateway's own Python code", () => {
  let office: Office;
  beforeAll(async () => {
    office = await openOffice();
  }, 60_000);

  it("CC-05 CC-06 holds what the device stored, after a warm period and a power cut", () => {
    // Several devices, because a cut can also happen after the last byte of a record.
    for (let seed = 0; seed < 10; seed++) {
      const station = new Station(modules, seeded(seed));
      station.setLidOpen(true);
      run(station, 60);
      station.cutPower();
      run(station, 10);
      station.switchOn();
      run(station, 20);
      const trip = valid(office.checkReport(office.makeReport(station.received!, station.now)));
      const { records, trip: stored } = station.snapshot;
      expect(trip.simulated).toBe(true);
      expect(trip.readings).toEqual(records.map((r) => [r.seconds, r.load, r.air]));
      expect(trip.summary.records).toBe(records.length);
      expect(trip.summary.missing_records).toBe(0);
      const warm = records.find((r) => r.load > stored.high)!;
      expect(trip.summary.alarms[0]).toMatchObject({ kind: "too_warm", from: warm.seconds });
      expect(trip.summary.silences).toHaveLength(1);
      expect(trip.summary.lid_openings?.[0]?.from).toBe(stored.started);
      expect(trip.summary.battery_millivolts).toBe(5150);
    }
  });

  it("DEMO-02 notices a changed temperature", () => {
    const station = new Station(modules, seeded(1));
    run(station, 30);
    const report = office.makeReport(station.received!, station.now);
    const highest = Math.max(...station.snapshot.records.map((r) => r.load));
    const { text, before, after } = tamper(report);
    expect([before, after]).toEqual([highest, highest - 200]);
    expect(office.checkReport(text)).toMatchObject({
      valid: false,
      reason: expect.stringContaining("signature") as string,
    });
    expect(office.checkReport("no report")).toMatchObject({ valid: false });
  });

  it("CC-05 has nothing to report until a new trip has arrived", () => {
    const station = new Station(modules, seeded(1));
    expect(station.received).toBeUndefined();
    run(station, 10);
    expect(station.received?.records).toHaveLength(10);
    station.startTrip(1);
    expect(station.received).toBeUndefined();
    run(station, 5);
    expect(station.received?.records).toHaveLength(5);
  });
});
