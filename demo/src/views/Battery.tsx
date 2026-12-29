import type { ComponentChildren } from "preact";
import { Check } from "./Check.tsx";
import type { StationControl } from "./use-station.ts";

export function Battery({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const battery = state.records.at(-1)?.battery;
  return (
    <section className="panel controls" aria-labelledby="battery-title">
      <h2 id="battery-title">Battery</h2>
      <p>
        The logger runs on three lithium AA cells. Their voltage hardly changes until they are
        nearly empty, so the warning comes late, at 4.35 V. By a rough estimate from the graph
        of the maker there are three days left then. Real cells still have to confirm that.
      </p>
      <dl className="results">
        <div>
          <dt>Last measured</dt>
          <dd>{battery ? `${(battery / 1000).toFixed(2)} V` : "Nothing yet"}</dd>
        </div>
      </dl>
      <Check
        label="Use nearly empty cells"
        checked={state.batteryLow}
        onChange={(on) => act((station) => station.setBatteryLow(on))}
      />
    </section>
  );
}
