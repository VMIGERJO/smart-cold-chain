import { describe, expect, it } from "vitest";
import { PracticeSet, practiceTrips } from "../src/sim/practice.ts";
import { Alarm, limitsOf } from "../src/sim/types.ts";
import { modules } from "./modules.ts";

describe("practice trips", () => {
  const trips = practiceTrips(modules, 1, 40);

  it("makes the same trips again", () => {
    expect(practiceTrips(modules, 5, 2)).toEqual(trips.slice(4, 6));
  });

  it("CC-07 gives trips of every set, with and without a breach", () => {
    expect(new Set(trips.map((trip) => trip.set))).toEqual(new Set(Object.values(PracticeSet)));
    const alarms = new Set(trips.map((trip) => trip.breach?.alarm));
    expect(alarms).toEqual(new Set([undefined, Alarm.tooCold, Alarm.tooWarm]));
  });

  it("CC-02 marks the first reading outside the limits", () => {
    for (const { profile, load, breach } of trips) {
      const { low, high } = limitsOf[profile];
      const first = load.findIndex((t) => t !== null && (t < low || t > high));
      expect(breach?.minute).toBe(first < 0 ? undefined : first + 1);
      const kind = (load[first] ?? 0) < low ? Alarm.tooCold : Alarm.tooWarm;
      expect(breach?.alarm).toBe(first < 0 ? undefined : kind);
    }
  });
});
