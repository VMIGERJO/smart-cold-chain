import type { ComponentChildren } from "preact";
import { useEffect, useRef } from "preact/hooks";
import phone from "../diagram/cold-chain-phone.svg?raw";
import wide from "../diagram/cold-chain.svg?raw";
import type { Snapshot } from "../sim/station.ts";
import { type Reading, SendStatus, Warning } from "../sim/types.ts";
import { airText, alarmState, count } from "./format.ts";

const description =
  "A cool box with a load inside, a probe in the load and one in the outside air. A logger stores the temperatures and sends them by radio to a gateway. The gateway passes them to a dashboard on a laptop, which shows alarms and exports signed reports.";
const image = (svg: string): string =>
  svg.replace("<svg ", `<svg role="img" aria-label="${description}" `);
const drawing = {
  __html: `<div class="wide">${image(wide)}</div><div class="phone">${image(phone)}</div>`,
};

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
function liveTexts(state: Snapshot): Record<string, string> {
  const last = state.powered ? state.records.at(-1) : undefined;
  return {
    load: last ? screen(last) : "",
    air: last ? airText(last) : "no power",
    radio: radio(state),
    warning: warningText(state),
    alarm: state.signals?.light ? state.signals.text : "off",
  };
}

/** The whole system in one picture, the same one as on the portfolio page. */
export function Diagram({ state }: { state: Snapshot }): ComponentChildren {
  const box = useRef<HTMLDivElement>(null);
  useEffect(() => {
    for (const [name, text] of Object.entries(liveTexts(state))) {
      for (const element of box.current?.querySelectorAll(`[data-live="${name}"]`) ?? []) {
        element.textContent = text;
      }
    }
  }, [state]);
  return (
    <figure className="panel drawing">
      <div ref={box} data-alarm={alarmState(state.signals)} dangerouslySetInnerHTML={drawing} />
      <figcaption className="muted small">
        The hardware in this drawing is simulated.
      </figcaption>
    </figure>
  );
}
