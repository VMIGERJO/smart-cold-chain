import { type ThingToTry, TryPanel } from "@vmigerjo/ui-kit/demo";
import type { ComponentChildren } from "preact";
import { message } from "./status.ts";
import type { StationControl } from "./use-station.ts";

/** Sits in a `beside` with the chart or map that it changes. */
export function Try({ control }: { control: StationControl }): ComponentChildren {
  const { state, act, running, setRunning, startOver } = control;
  const { lidOpen, powered, outOfReach, unplugged } = state;
  const things: ThingToTry[] = [
    {
      id: "box",
      on: lidOpen,
      label: lidOpen ? "Close the lid" : "Open the lid",
      text: "Warm air gets in. Wait for the bell.",
      run: () => act((station) => station.setLidOpen(!lidOpen)),
    },
    {
      id: "logger",
      on: !powered,
      label: powered ? "Cut the power" : "Power back on",
      text: "Readings that were already stored have to survive this.",
      run: () => act((station) => (powered ? station.cutPower() : station.switchOn())),
    },
    {
      id: "radio",
      on: outOfReach,
      label: outOfReach ? "Radio back on" : "Block the radio",
      text: "New readings wait in the logger until it can send again.",
      run: () => act((station) => station.setOutOfReach(!outOfReach)),
    },
    {
      id: "probe",
      on: unplugged,
      label: unplugged ? "Plug it back in" : "Unplug the probe",
      text: "After three failed readings the logger raises the alarm.",
      run: () => act((station) => station.setUnplugged(!unplugged)),
    },
  ];
  return (
    <TryPanel
      things={things}
      status={message(state).text}
      running={running}
      setRunning={setRunning}
      startOver={startOver}
    />
  );
}
