import { Profile } from "./types.ts";

/** What goes into the box. Weights in kg, temperatures in °C. */
export interface Packing {
  loadKg: number;
  load: number;
  /** Water in the ice packs, frozen or not. */
  iceKg: number;
  ice: number;
}

export const Packs = { none: 0, two: 1, four: 2, freezer: 3 } as const;
export type Packs = (typeof Packs)[keyof typeof Packs];

/** What a visitor chooses before a trip. */
export interface Choice {
  loadKg: number;
  packs: Packs;
}

/** A light load, so that an open lid soon leads to an alarm. */
export const FIRST_CHOICE: Choice = { loadKg: 1, packs: Packs.two };

const PACK_KG = 0.4;

const icePacks: Record<Packs, { iceKg: number; ice: number }> = {
  [Packs.none]: { iceKg: 0, ice: 0 },
  [Packs.two]: { iceKg: 2 * PACK_KG, ice: 0 },
  [Packs.four]: { iceKg: 4 * PACK_KG, ice: 0 },
  [Packs.freezer]: { iceKg: 4 * PACK_KG, ice: -18 },
};

/** A load that has to stay at room temperature travels with packs of water, not ice. */
export function packingFor(profile: Profile, { loadKg, packs }: Choice): Packing {
  if (profile === Profile.platelets) {
    return { loadKg, load: 22, iceKg: icePacks[packs].iceKg, ice: 22 };
  }
  return { loadKg, load: 4, ...icePacks[packs] };
}

/** The air around the box, a little warmer and colder during the day. */
export const outsideAir = (minute: number): number =>
  21 + 2 * Math.sin(minute / 130) + 0.3 * Math.sin(minute / 7);
