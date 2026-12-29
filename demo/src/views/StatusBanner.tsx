import { Banner } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import type { Restart, Snapshot } from "../sim/station.ts";
import { count, loadText } from "./format.ts";
import { Alarm, FORECAST_MINUTES, type StoredRecord, Warning } from "../sim/types.ts";
import type { StationControl } from "./use-station.ts";

function unfinished({ keptUnfinished, skippedHalf }: Restart): string {
  if (keptUnfinished)
    return "The one it was busy saving turned out to be complete, so that is kept too.";
  if (skippedHalf) return "The one it was busy saving is only half there, so it gets skipped.";
  return "";
}

interface Message {
  title: string;
  text: string;
  attention: boolean;
}

function warningMessage(state: Snapshot): Message {
  const { low, high } = state.trip;
  const index = state.forecast?.findIndex((celsius) => celsius < low || celsius > high) ?? -1;
  const minutes = FORECAST_MINUTES[index];
  const cold = state.warning === Warning.coldSoon;
  return {
    title: `Warning: ${state.signals?.text}`,
    text: `The AI model expects the load to go ${cold ? "below" : "above"} ${(cold ? low : high) / 100} °C ${minutes ? `within ${minutes} minutes` : "soon"}. The alarm sounds only when that happens.`,
    attention: true,
  };
}

function alarmMessage(state: Snapshot, last: StoredRecord): Message {
  const { low, high } = state.trip;
  return {
    title: `ALARM: ${state.signals?.text}`,
    text:
      last.alarm === Alarm.noReading
        ? "The load probe has stopped answering, so the temperature of the load is unknown."
        : `The load is at ${loadText(last)}, and has to stay between ${low / 100} and ${high / 100} °C. The alarm ends when it is 0.2 °C inside the limits again.`,
    attention: true,
  };
}

function message(state: Snapshot): Message {
  const { lastRestart, lostEver, records } = state;
  if (lostEver > 0) {
    return {
      title: `${count(lostEver, "reading")} lost`,
      text: "That is a bug in the code, because stored readings should survive a power cut.",
      attention: true,
    };
  }
  if (!state.powered) {
    return {
      title: "The power is off",
      text: "It went off halfway through saving a reading. The box is still warming up, so the chart will have a gap until you switch the device back on.",
      attention: true,
    };
  }
  const last = records.at(-1);
  if (last && last.alarm !== Alarm.none) return alarmMessage(state, last);
  if (state.warning !== Warning.none) return warningMessage(state);
  if (state.full) {
    return {
      title: "The memory is full",
      text: `The device keeps its ${count(records.length, "reading")} and refuses new ones. This demo uses a small memory so you can watch it fill up. The planned chip has room for 45 days. A new trip empties it.`,
      attention: true,
    };
  }
  if (lastRestart) {
    return {
      title: "Recording again, nothing lost",
      text: `The device went through its memory and found all ${count(lastRestart.confirmed, "reading")} stored before the cut. ${unfinished(lastRestart)}`,
      attention: false,
    };
  }
  return {
    title: "Recording",
    text: "Try cutting the power. Every reading that was already stored should still be there when you switch it back on.",
    attention: false,
  };
}

export function StatusBanner({ control }: { control: StationControl }): ComponentChildren {
  const { state, act, startOver } = control;
  const { title, text, attention } = message(state);
  return (
    <Banner title={title} text={text} attention={attention} live>
      {state.powered && state.full && (
        <button type="button" onClick={startOver}>
          Start over
        </button>
      )}
      {state.powered && !state.full && (
        <button type="button" onClick={() => act((station) => station.cutPower())}>
          Cut the power
        </button>
      )}
      {!state.powered && (
        <button type="button" onClick={() => act((station) => station.switchOn())}>
          Switch it on
        </button>
      )}
    </Banner>
  );
}
