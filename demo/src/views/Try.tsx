import type { ComponentChildren } from "preact";
import { showPicture } from "./show-picture.ts";
import { message } from "./status.ts";
import type { StationControl } from "./use-station.ts";
import type { Part } from "./views.ts";

/** Sits in a `beside` with the chart or map that it changes. */
export function Try({ control }: { control: StationControl }): ComponentChildren {
  const { state, act, running, setRunning, startOver } = control;
  const { lidOpen, powered, outOfReach, unplugged } = state;
  const things: { part: Part; on: boolean; label: string; text: string; run: () => void }[] = [
    {
      part: "box",
      on: lidOpen,
      label: lidOpen ? "Close the lid" : "Open the lid",
      text: "Warm air gets in. Wait for the bell.",
      run: () => act((station) => station.setLidOpen(!lidOpen)),
    },
    {
      part: "logger",
      on: !powered,
      label: powered ? "Cut the power" : "Power back on",
      text: "Readings that were already stored have to survive this.",
      run: () => act((station) => (powered ? station.cutPower() : station.switchOn())),
    },
    {
      part: "radio",
      on: outOfReach,
      label: outOfReach ? "Radio back on" : "Block the radio",
      text: "New readings wait in the logger until it can send again.",
      run: () => act((station) => station.setOutOfReach(!outOfReach)),
    },
    {
      part: "probe",
      on: unplugged,
      label: unplugged ? "Plug it back in" : "Unplug the probe",
      text: "After three failed readings the logger raises the alarm.",
      run: () => act((station) => station.setUnplugged(!unplugged)),
    },
  ];
  return (
    <section className="panel try" aria-labelledby="try-title">
      <div className="try-head">
        <h2 id="try-title">Try something</h2>
        <div className="row">
          <button type="button" className="plain" onClick={() => setRunning(!running)}>
            {running ? "Pause" : "Continue"}
          </button>
          <button type="button" className="plain" onClick={startOver}>
            Start over
          </button>
        </div>
      </div>
      {/* The strip above has room for the title only on a phone. */}
      <p className="status-text small">{message(state).text}</p>
      <ul>
        {things.map(({ part, on, label, text, run }, place) => (
          <li key={part} style={{ "--place": place }}>
            <button
              type="button"
              className={on ? "is-on" : "quiet"}
              onClick={(event) => {
                run();
                showPicture(event.currentTarget);
              }}
            >
              {label}
            </button>
            <span className="muted small">
              <b>{label}: </b>
              {text}
            </span>
          </li>
        ))}
      </ul>
    </section>
  );
}
