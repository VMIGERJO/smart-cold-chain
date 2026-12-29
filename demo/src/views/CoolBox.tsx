import type { ComponentChildren } from "preact";
import { Check } from "./Check.tsx";
import { Trip } from "./Trip.tsx";
import type { StationControl } from "./use-station.ts";

export function CoolBox({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  return (
    <div className="halves">
      <section className="panel controls" aria-labelledby="box-title">
        <h2 id="box-title">Inside the box</h2>
        <p>
          The box is a heat model. It works out how warmth gets through the walls and an open
          lid, and how the ice packs and the load take it up.
        </p>
        <dl className="results">
          <div>
            <dt>Ice left</dt>
            <dd>{Math.round(state.frozen * 100)}%</dd>
          </div>
          <div>
            <dt>Load</dt>
            <dd>{state.packed.loadKg} kg</dd>
          </div>
        </dl>
        <Check
          label="Open the lid"
          checked={state.lidOpen}
          onChange={(on) => act((station) => station.setLidOpen(on))}
        />
      </section>
      <Trip key={state.trip.number} control={control} />
    </div>
  );
}
