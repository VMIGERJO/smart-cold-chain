import { readFileSync } from "node:fs";
import { expect, test } from "vitest";
import { areas, order, partNames, viewOf } from "../src/views/views.ts";

const drawing = readFileSync(new URL("../src/diagram/cold-chain.svg", import.meta.url), "utf8");

test("every part has its own address", () => {
  for (const part of order) expect(viewOf(`#${part}`)).toBe(part);
});

test("an unknown address shows the overview", () => {
  expect(viewOf("")).toBe("overview");
  expect(viewOf("#overview")).toBe("overview");
  expect(viewOf("#something")).toBe("overview");
});

test("every part has an area, and its name is in the drawing", () => {
  for (const part of order) {
    expect(areas[part]).toMatch(/^M.*z$/);
    expect(drawing).toContain(`>${partNames[part]}<`);
  }
});
