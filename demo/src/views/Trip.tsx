import type { ComponentChildren } from "preact";
import { useState } from "preact/hooks";
import { type Choice, Packs } from "../sim/box.ts";
import { Profile } from "../sim/types.ts";
import type { StationControl } from "./use-station.ts";

const profiles: [Profile, string][] = [
  [Profile.cold, "2 to 8 °C"],
  [Profile.redCells, "2 to 6 °C"],
  [Profile.platelets, "20 to 24 °C"],
];

const weights = [1, 3, 8];

const packsText: [Packs, string][] = [
  [Packs.none, "None"],
  [Packs.two, "Two, starting to melt"],
  [Packs.four, "Four, starting to melt"],
  [Packs.freezer, "Four, straight from the freezer"],
];

export function Trip({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const [profile, setProfile] = useState<Profile>(state.trip.profile);
  const [choice, setChoice] = useState<Choice>(state.packed);
  const warm = profile === Profile.platelets;
  return (
    <section className="panel trip" aria-labelledby="trip-title">
      <h2 id="trip-title">Trip {state.trip.number}</h2>
      <p>
        Pack a box for the next trip, and start it. That erases the memory of the logger, so it
        first makes sure that the gateway has every reading.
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
      <div className="row packing">
        <label className="field">
          Load
          <select
            value={choice.loadKg}
            onChange={(event) =>
              setChoice({ ...choice, loadKg: Number(event.currentTarget.value) })
            }
          >
            {weights.map((kg) => (
              <option key={kg} value={kg}>
                {kg} kg
              </option>
            ))}
          </select>
        </label>
        <label className="field">
          {warm ? "Packs of water at 22 °C" : "Ice packs"}
          <select
            value={warm && choice.packs === Packs.freezer ? Packs.four : choice.packs}
            onChange={(event) =>
              setChoice({ ...choice, packs: Number(event.currentTarget.value) as Packs })
            }
          >
            {packsText
              .filter(([packs]) => !warm || packs !== Packs.freezer)
              .map(([packs, text]) => (
                <option key={packs} value={packs}>
                  {warm ? text.split(",")[0] : text}
                </option>
              ))}
          </select>
        </label>
      </div>
      <div className="row">
        <button
          type="button"
          onClick={() => act((station) => station.startTrip(profile, choice))}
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
