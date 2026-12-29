import type { Snapshot } from "../sim/station.ts";
import { type Reading, SendStatus, Warning } from "../sim/types.ts";
import { airText, count } from "./format.ts";

function radio({ powered, records, received, sending }: Snapshot): string {
  if (!powered) return "no power";
  if (sending === SendStatus.noAnswer) {
    return `out of reach, ${count(records.length - received, "reading")} waiting`;
  }
  return `${count(received, "reading")} arrived`;
}

/** One decimal, because the screen of the logger is small. */
const screen = ({ load, loadStatus }: Reading): string =>
  loadStatus === 0 ? `${(load / 100).toFixed(1)} °C` : "?";

function warningText({ powered, forecast, warning }: Snapshot): string {
  if (!powered) return "off";
  if (warning !== Warning.none) return warning === Warning.coldSoon ? "cold soon" : "warm soon";
  return forecast ? "no limit coming" : "no forecast";
}

/** The texts in the drawing that change, by their data-live name. */
export function liveTexts(state: Snapshot): Record<string, string> {
  const last = state.powered ? state.records.at(-1) : undefined;
  return {
    load: last ? screen(last) : "",
    air: last ? airText(last) : "no power",
    radio: radio(state),
    warning: warningText(state),
    alarm: state.signals?.light ? state.signals.text : "off",
  };
}
