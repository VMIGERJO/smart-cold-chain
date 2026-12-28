import type { ComponentChildren } from "preact";
import { useState } from "preact/hooks";
import { Profile } from "../sim/types.ts";
import type { StationControl } from "./use-station.ts";

const profiles: [Profile, string][] = [
  [Profile.cold, "2 to 8 °C"],
  [Profile.redCells, "2 to 6 °C"],
  [Profile.platelets, "20 to 24 °C"],
];

export function Trip({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const [profile, setProfile] = useState<Profile>(state.trip.profile);
  return (
    <section className="panel trip" aria-labelledby="trip-title">
      <h2 id="trip-title">Trip {state.trip.number}</h2>
      <p>
        Choose the limits for the next trip and start it with a freshly packed box. That erases
        the memory of the logger, so it first makes sure that the gateway has every reading.
      </p>
      <fieldset className="choice">
        <legend>Keep the load at</legend>
        {profiles.map(([value, label]) => (
          <label key={value}>
            <input
              type="radio"
              name="profile"
              checked={profile === value}
              onChange={() => setProfile(value)}
            />
            {label}
          </label>
        ))}
      </fieldset>
      <div className="row">
        <button
          type="button"
          onClick={() => act((station) => station.startTrip(profile))}
          disabled={!state.powered}
        >
          Start trip {state.trip.number + 1}
        </button>
      </div>
      <output>
        {state.startRefused &&
          "The logger refused, because the gateway does not have every reading yet. Bring it back in reach and wait until it has caught up."}
      </output>
    </section>
  );
}
