import { INITIALIZE, type Modules, systemCalls } from "./hardware.ts";
import type { Alarm, Profile } from "./types.ts";

/** The same numbers as PracticeSet in practice_trip.hpp. */
export const PracticeSet = { train: 0, validation: 1, test: 2, otherBoxes: 3 } as const;
export type PracticeSet = (typeof PracticeSet)[keyof typeof PracticeSet];

/** One simulated trip, as a prediction would see it, and what was in the box. */
export interface PracticeTrip {
  number: number;
  set: PracticeSet;
  profile: Profile;
  /** Hundredths of a degree, one for each minute. Null when the reading failed. */
  load: (number | null)[];
  /** The first reading outside the limits, in minutes since the start. */
  breach: { minute: number; alarm: Alarm } | undefined;
  loadKg: number;
  iceKg: number;
}

interface PracticeExports {
  [INITIALIZE]?: () => void;
  make_trip: (seed: number, number: number) => number;
  load: (index: number) => number;
  load_status: (index: number) => number;
  alarm: (index: number) => number;
  breach: () => number;
  set_of_trip: () => number;
  profile: () => number;
  load_kg: () => number;
  ice_kg: () => number;
}

/** The seed that the C++ program uses too, so trip 7 here is trip 7 in its files. */
const SEED = 1;

/** Makes trips `first` to `first + count - 1`. */
export function practiceTrips(modules: Modules, first: number, count: number): PracticeTrip[] {
  const instance = new WebAssembly.Instance(modules.practice, systemCalls(modules.practice));
  const code = instance.exports as unknown as PracticeExports;
  code[INITIALIZE]?.();
  return Array.from({ length: count }, (_, i) => {
    const number = first + i;
    const minutes = code.make_trip(SEED, number);
    const minute = code.breach();
    return {
      number,
      set: code.set_of_trip() as PracticeSet,
      profile: code.profile() as Profile,
      load: Array.from({ length: minutes }, (_reading, index) =>
        code.load_status(index) === 0 ? code.load(index) : null,
      ),
      breach: minute ? { minute, alarm: code.alarm(minute - 1) as Alarm } : undefined,
      loadKg: code.load_kg(),
      iceKg: code.ice_kg(),
    };
  });
}
