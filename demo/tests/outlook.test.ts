import { expect, it } from "vitest";
import { Station } from "../src/sim/station.ts";
import { Alarm } from "../src/sim/types.ts";
import { liveTexts } from "../src/views/live-texts.ts";
import { outlook } from "../src/views/outlook.ts";
import { modules, seeded } from "./modules.ts";

const start = (): Station => {
  const station = new Station(modules, seeded(1));
  for (let i = 0; i < 60; i++) station.step();
  return station;
};

it("CC-07 says that the load stays within the limits", () => {
  expect(outlook(start().snapshot)).toBe("Stays within 2 to 8 °C");
});

it("CC-07 names the limit and the time left, until the load is over it", () => {
  const station = start();
  station.setLidOpen(true);
  const seen = new Set<string>();
  for (let i = 0; i < 120 && station.snapshot.records.at(-1)?.alarm === Alarm.none; i++) {
    station.step();
    seen.add(outlook(station.snapshot));
  }
  expect(seen).toContain("Above 8 °C within 60 min");
  expect(seen).toContain("Above 8 °C within 15 min");
  expect(outlook(station.snapshot)).toBe("Already above 8 °C");
  expect(liveTexts(station.snapshot).warning).toBe("limit passed");
});

it("CC-07 gives a reason when there is no forecast", () => {
  const station = start();
  station.setModelDamaged(true);
  station.step();
  expect(outlook(station.snapshot)).toBe("No forecast: damaged model");
  expect(liveTexts(station.snapshot).warning).toBe("no forecast");
  station.cutPower();
  expect(outlook(station.snapshot)).toBe("No forecast without power");
});
