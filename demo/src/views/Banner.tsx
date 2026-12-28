import type { ComponentChildren } from "preact";
import type { Restart, Snapshot } from "../sim/station.ts";
import { count } from "./format.ts";
import type { StationControl } from "./use-station.ts";

function unfinished({ keptUnfinished, skippedHalf }: Restart): string {
  if (keptUnfinished)
    return "The reading it was writing had just arrived whole, so it was kept.";
  if (skippedHalf) return "It found half a reading from the moment of the cut, and skipped it.";
  return "";
}

function message(state: Snapshot): { title: string; text: string; attention: boolean } {
  const { lastRestart, lostEver, records } = state;
  if (lostEver > 0) {
    return {
      title: `${count(lostEver, "reading")} lost`,
      text: "This should never happen: the code has a fault.",
      attention: true,
    };
  }
  if (!state.powered) {
    return {
      title: "The power is off",
      text: "The cut came while a reading was being written. The device has forgotten everything except what is in its memory chip. The box keeps warming up, and nobody measures it.",
      attention: true,
    };
  }
  if (state.full) {
    return {
      title: "The memory is full",
      text: `It refuses new readings and keeps all ${count(records.length, "old one")}. The memory is small here, so that you can see it fill. The planned chip holds 45 days.`,
      attention: true,
    };
  }
  if (lastRestart) {
    return {
      title: "Recording again, nothing lost",
      text: `After the power cut, the device read its memory and found all ${count(lastRestart.confirmed, "confirmed reading")}. ${unfinished(lastRestart)}`,
      attention: false,
    };
  }
  return {
    title: "Recording",
    text: "Cut the power whenever you like. A reading that was confirmed as stored must still be there afterwards.",
    attention: false,
  };
}

export function Banner({ control }: { control: StationControl }): ComponentChildren {
  const { state, act, startOver } = control;
  const { title, text, attention } = message(state);
  return (
    <section className={attention ? "banner attention" : "banner"} aria-label="Status">
      <div aria-live="polite">
        <h2>{title}</h2>
        <p>{text}</p>
      </div>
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
    </section>
  );
}
