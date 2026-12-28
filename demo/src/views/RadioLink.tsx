import type { ComponentChildren } from "preact";
import type { Snapshot } from "../sim/station.ts";
import { SendStatus } from "../sim/types.ts";
import { count } from "./format.ts";
import type { StationControl } from "./use-station.ts";

function status(state: Snapshot): string {
  const { powered, received, receivedWrong, records, sending } = state;
  const waiting = records.length - received;
  if (receivedWrong > 0) {
    return `${count(receivedWrong, "reading")} arrived wrong. That is a bug in the code.`;
  }
  if (!powered) return "The logger has no power, so it sends nothing.";
  if (waiting === 0) return "The gateway has every reading.";
  if (sending === SendStatus.noAirtime) {
    return "The logger is catching up. It has used its airtime for now, and sends more every few minutes.";
  }
  return "The gateway doesn't answer. New readings wait in the memory of the logger, which asks again every minute.";
}

export function RadioLink({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const { airtime, outOfReach, received, records } = state;
  const facts: [string, string][] = [
    ["Arrived at the gateway", received.toLocaleString("en")],
    ["Waiting in the logger", (records.length - received).toLocaleString("en")],
    ["Airtime in the last hour", `${airtime.toFixed(1)} s of 36 s`],
  ];
  return (
    <section className="panel radio" aria-labelledby="radio-title">
      <div className="about">
        <div>
          <h2 id="radio-title">Radio link</h2>
          <p>
            Each reading goes to a gateway, a receiver that could stand in a van or a storage
            room. On this frequency, European rules allow a device to transmit for 36 seconds an
            hour, so after a long outage the logger spreads out what it still has to send.
          </p>
        </div>
        <button
          type="button"
          onClick={() => act((station) => station.setOutOfReach(!outOfReach))}
        >
          {outOfReach ? "Bring it back in reach" : "Take it out of reach"}
        </button>
      </div>
      <output>{status(state)}</output>
      <dl className="results">
        {facts.map(([name, value]) => (
          <div key={name}>
            <dt>{name}</dt>
            <dd>{value}</dd>
          </div>
        ))}
      </dl>
    </section>
  );
}
