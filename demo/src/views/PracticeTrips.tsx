import type { ComponentChildren } from "preact";
import { useMemo, useState } from "preact/hooks";
import type { Modules } from "../sim/hardware.ts";
import { PracticeSet, type PracticeTrip, practiceTrips } from "../sim/practice.ts";
import { Alarm, limitsOf } from "../sim/types.ts";
import { clock } from "./format.ts";

const AT_ONCE = 12;
/** The same number of trips as the C++ program makes. */
const ALL = 1000;

const WIDTH = 240;
const HEIGHT = 90;
/** How far the drawing goes beyond the limits, in hundredths of a degree. */
const MARGIN = 500;
/** One point for each five minutes is enough at this size. */
const EVERY = 5;

const setNames: Record<PracticeSet, string> = {
  [PracticeSet.train]: "to learn from",
  [PracticeSet.validation]: "to choose a model with",
  [PracticeSet.test]: "kept for the test",
  [PracticeSet.otherBoxes]: "kept for the test, unusual box",
};

function Curve({ trip }: { trip: PracticeTrip }): ComponentChildren {
  const { low, high } = limitsOf[trip.profile];
  const x = (minute: number): number => (minute / trip.load.length) * WIDTH;
  const y = (load: number): number =>
    HEIGHT - ((load - (low - MARGIN)) / (high - low + 2 * MARGIN)) * HEIGHT;
  let path = "";
  let command = "M";
  for (let i = 0; i < trip.load.length; i += EVERY) {
    const load = trip.load[i];
    if (load === null || load === undefined) continue;
    path += `${command}${x(i + 1).toFixed(1)} ${y(load).toFixed(1)}`;
    command = "L";
  }
  return (
    <svg viewBox={`0 0 ${WIDTH} ${HEIGHT}`} aria-hidden="true">
      <rect className="allowed" x="0" y={y(high)} width={WIDTH} height={y(low) - y(high)} />
      {trip.breach && (
        <line
          className="breach"
          x1={x(trip.breach.minute)}
          x2={x(trip.breach.minute)}
          y1="0"
          y2={HEIGHT}
        />
      )}
      <path d={path} />
    </svg>
  );
}

function outcome({ breach, load }: PracticeTrip): string {
  if (!breach) return `Within the limits for ${clock(load.length)}`;
  const kind = breach.alarm === Alarm.tooCold ? "Too cold" : "Too warm";
  return `${kind} after ${clock(breach.minute)}`;
}

function Tile({ trip }: { trip: PracticeTrip }): ComponentChildren {
  const { low, high } = limitsOf[trip.profile];
  return (
    <li>
      <Curve trip={trip} />
      <strong>{outcome(trip)}</strong>
      <span className="muted small">
        Trip {trip.number}, {low / 100} to {high / 100} °C, {trip.loadKg.toFixed(1)} kg load,{" "}
        {trip.iceKg.toFixed(1)} kg packs, {setNames[trip.set]}
      </span>
    </li>
  );
}

export function PracticeTrips({ modules }: { modules: Modules }): ComponentChildren {
  const [first, setFirst] = useState(1);
  const trips = useMemo(() => practiceTrips(modules, first, AT_ONCE), [modules, first]);
  return (
    <section className="panel practice" aria-labelledby="practice-title">
      <div className="about">
        <div>
          <h2 id="practice-title">Simulated practice trips</h2>
          <p>
            The planned AI model has to learn from many trips. A heat model makes them: it
            calculates how warmth gets through the walls and an open lid, and how the ice packs
            and the load take it up. These trips are not measurements. A model that trains on
            them may only learn this calculation, so its forecast still has to be checked on
            trips with a real box.
          </p>
        </div>
        <button
          type="button"
          onClick={() => setFirst(first + 2 * AT_ONCE > ALL ? 1 : first + AT_ONCE)}
        >
          Make {AT_ONCE} others
        </button>
      </div>
      <ul className="legend">
        <li className="load">Temperature of the load</li>
        <li className="allowed">Allowed</li>
        <li className="breach">First reading outside the limits</li>
      </ul>
      <ul className="tiles">
        {trips.map((trip) => (
          <Tile key={trip.number} trip={trip} />
        ))}
      </ul>
    </section>
  );
}
