import { readFileSync } from "node:fs";
import { expect, test } from "vitest";
import { areas, order, partNames, phoneAreas, viewOf } from "../src/views/views.ts";

const read = (name: string): string =>
  readFileSync(new URL(`../src/diagram/${name}.svg`, import.meta.url), "utf8");
const wide = read("cold-chain");
const phone = read("cold-chain-phone");

test("every part has its own address", () => {
  for (const part of order) expect(viewOf(`#${part}`)).toBe(part);
});

test("an unknown address shows the overview", () => {
  expect(viewOf("")).toBe("overview");
  expect(viewOf("#overview")).toBe("overview");
  expect(viewOf("#something")).toBe("overview");
});

test("DEMO-08: every part has an area, and its name is in both drawings", () => {
  for (const part of order) {
    expect(areas[part]).toMatch(/^M.*z$/);
    expect(phoneAreas[part]).toMatch(/^M.*z$/);
    expect(wide).toContain(`>${partNames[part]}<`);
    expect(phone).toContain(`>${partNames[part]}<`);
  }
});

test("DEMO-09: both drawings have a place for the row of squares", () => {
  for (const svg of [wide, phone]) {
    expect(svg.match(/<g data-name="memory">/g)).toHaveLength(1);
  }
});

test("DEMO-08: both drawings have the same parts and live texts", () => {
  const names = (svg: string): string[] =>
    [...svg.matchAll(/data-(?:part|live)="[^"]*"/g)].map(([name]) => name).toSorted();
  // The phone has no room for the line about the calibration.
  expect(names(phone)).toEqual(
    names(wide).filter((name) => name !== 'data-part="calibration"'),
  );
});
