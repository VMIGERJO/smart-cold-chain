import type { ComponentChildren } from "preact";
import { Screen } from "./Screen.tsx";
import type { StationControl } from "./use-station.ts";

export function AlarmPanel({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const { signals, trip } = state;
  const onOff = (on: boolean | undefined): string => (on ? "On" : "Off");
  const facts: [string, string][] = [
    ["Light", onOff(signals?.light)],
    ["Buzzer", onOff(signals?.sound)],
  ];
  return (
    <section className="panel alarm-panel" aria-labelledby="alarm-title">
      <h2 id="alarm-title">Alarm</h2>
      <p>
        The logger compares every reading with the limits of this trip, {trip.low / 100} and{" "}
        {trip.high / 100} °C. The first one outside them sets off the alarm, and so do three
        failed readings in a row. To see it sooner, open the lid. The display can also show a
        warning beforehand, which comes from the forecast.
      </p>
      <Screen dots={signals?.screen} text={signals?.text ?? "Off"} />
      <dl className="results">
        {facts.map(([name, value]) => (
          <div key={name}>
            <dt>{name}</dt>
            <dd>{value}</dd>
          </div>
        ))}
      </dl>
      <div className="row">
        <button
          type="button"
          onClick={() => act((station) => station.silence())}
          disabled={!signals?.sound}
        >
          Silence the buzzer
        </button>
      </div>
    </section>
  );
}
