import { Profile } from "./types.ts";

/** A simple curve for a cool box that warms up. The planned heat model comes later. */
export interface Box {
  load: number;
  air: number;
}

const CLOSED_MINUTES = 700;
const OPEN_MINUTES = 110;

/** A box that was packed for this load. */
export const newBox = (profile: Profile): Box => ({
  load: profile === Profile.platelets ? 22 : 3.5,
  air: 21,
});

/** The box one minute later. The load drifts to the air temperature, faster with an open lid. */
export function nextMinute(box: Box, minute: number, lidOpen: boolean): Box {
  const air = 21 + 2 * Math.sin(minute / 130) + 0.3 * Math.sin(minute / 7);
  const load = box.load + (air - box.load) / (lidOpen ? OPEN_MINUTES : CLOSED_MINUTES);
  return { load, air };
}
