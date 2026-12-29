import { readFileSync } from "node:fs";
import { expect, test } from "vitest";
import { hardware, hardwareNames, pinsOf } from "../src/views/wiring.ts";

const read = (path: string): string => readFileSync(new URL(path, import.meta.url), "utf8");
const logger = read("../../firmware/logger/main/main.cpp");
const radio = read("../../firmware/components/cold_chain_radio/src/board_radio.cpp");
const drawing = read("../src/diagram/hardware.svg");

const pin = (source: string, name: string): number => {
  const found = new RegExp(`\\b${name} = (?:GPIO_NUM_)?(\\d+);`).exec(source);
  if (!found) throw new Error(`${name} is not in the firmware`);
  return Number(found[1]);
};

test("DEMO-08: the pins on the page are the pins in the firmware", () => {
  expect(pinsOf("probes")).toEqual([pin(logger, "kProbes")]);
  expect(pinsOf("lid")).toEqual([pin(logger, "kLid")]);
  expect(pinsOf("button")).toEqual([pin(logger, "kButton"), pin(logger, "kLight")]);
  expect(pinsOf("buzzer")).toEqual([pin(logger, "kBuzzer")]);
  expect(pinsOf("batteries")).toEqual([pin(logger, "kBattery")]);
  expect(pinsOf("display")).toEqual([
    pin(logger, "kDisplaySelect"),
    pin(radio, "kClock"),
    pin(radio, "kToRadio"),
  ]);
});

test("DEMO-08: every hardware part can be selected in the drawing", () => {
  for (const part of hardwareNames) {
    expect(drawing).toContain(`data-open="${part}"`);
    expect(hardware[part].text).not.toBe("");
  }
  expect(drawing.match(/data-open=/g)).toHaveLength(hardwareNames.length);
});

test("DEMO-08: every wire in the drawing belongs to a part", () => {
  for (const [, part] of drawing.matchAll(/data-wire="([^"]*)"/g)) {
    expect(hardwareNames).toContain(part);
  }
});
