import type { ComponentChildren } from "preact";
import { Packs } from "../sim/box.ts";
import { Profile } from "../sim/types.ts";
import { airText, loadText } from "./format.ts";
import type { StationControl } from "./use-station.ts";

function Check(props: {
  label: string;
  checked: boolean;
  onChange: (checked: boolean) => void;
}): ComponentChildren {
  return (
    <label className="check">
      <input
        type="checkbox"
        checked={props.checked}
        onChange={(event) => props.onChange(event.currentTarget.checked)}
      />
      {props.label}
    </label>
  );
}

export function Controls({ control }: { control: StationControl }): ComponentChildren {
  const { state, act, running, setRunning, startOver } = control;
  const last = state.powered ? state.records.at(-1) : undefined;
  return (
    <section className="panel controls" aria-label="Cool box">
      <dl className="now">
        <div>
          <dt>Load</dt>
          <dd className="big">{last ? loadText(last) : "No power"}</dd>
        </div>
        <div>
          <dt>Outside air</dt>
          <dd>{last ? airText(last) : "No power"}</dd>
        </div>
        {state.packed.packs !== Packs.none && state.trip.profile !== Profile.platelets && (
          <div>
            <dt>Ice left</dt>
            <dd>{Math.round(state.frozen * 100)}%</dd>
          </div>
        )}
      </dl>
      <fieldset>
        <legend>Make it harder</legend>
        <Check
          label="Open the lid"
          checked={state.lidOpen}
          onChange={(on) => act((station) => station.setLidOpen(on))}
        />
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
      </fieldset>
      <div className="buttons">
        <button type="button" className="quiet" onClick={() => setRunning(!running)}>
          {running ? "Pause" : "Continue"}
        </button>
        <button type="button" className="quiet" onClick={startOver}>
          Start over
        </button>
      </div>
    </section>
  );
}
