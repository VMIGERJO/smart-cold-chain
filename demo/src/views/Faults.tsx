import type { ComponentChildren } from "preact";
import { Check } from "./Check.tsx";
import type { StationControl } from "./use-station.ts";

/** Ways to break the load probe. */
export function Faults({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  return (
    <section className="panel controls" aria-label="Faults">
      <h2>Break the probe</h2>
      <div className="halves">
        <Check
          label="Unplug the load probe"
          checked={state.unplugged}
          onChange={(on) => act((station) => station.setUnplugged(on))}
        />
        <Check
          label="Short the probe wire"
          checked={state.shorted}
          onChange={(on) => act((station) => station.setShorted(on))}
        />
      </div>
    </section>
  );
}
