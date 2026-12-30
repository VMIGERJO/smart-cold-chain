import type { ComponentChildren } from "preact";
import type { Slot, Snapshot } from "../sim/station.ts";
import type { StoredRecord } from "../sim/types.ts";
import { count } from "./format.ts";

const COLUMNS = 64;
const CELL = 10;

/** One path for all squares of a kind, because a thousand elements would be slow. */
const path = (
  places: readonly number[],
  columns: number,
  shape: (x: number, y: number) => string,
): string =>
  places
    .map((place) => shape((place % columns) * CELL, Math.floor(place / columns) * CELL))
    .join("");

const square =
  (inset: number) =>
  (x: number, y: number): string => {
    const side = CELL - 2 * inset;
    return `M${x + inset} ${y + inset}h${side}v${side}h${-side}z`;
  };

/** A half-written slot is a cross without a square, so it does not depend on colour. */
const cross = (x: number, y: number): string => `M${x + 2} ${y + 2}l6 6M${x + 8} ${y + 2}l-6 6`;

/** A dash across the square, for a whole record without a load temperature. */
const dash = (x: number, y: number): string => `M${x + 2.5} ${y + 5}h5`;

/** The slots with a whole record that holds no load temperature, because the probe failed. */
export function withoutTemperature(
  slots: readonly Slot[],
  records: readonly StoredRecord[],
): number[] {
  // The records are in the same order as their slots, but a half-written slot has none.
  let next = 0;
  return slots.flatMap((slot, index) =>
    slot === "record" && records[next++]?.loadStatus !== 0 ? [index] : [],
  );
}

/** The slots of each kind. */
interface Contents {
  sent: number[];
  waiting: number[];
  torn: number[];
  unmeasured: number[];
  free: number[];
}

function contents({ slots, capacity, received, records }: Snapshot): Contents {
  const having = (kind: Slot): number[] => slots.flatMap((s, i) => (s === kind ? [i] : []));
  const stored = having("record");
  return {
    sent: stored.slice(0, received),
    waiting: stored.slice(received),
    torn: having("torn"),
    unmeasured: withoutTemperature(slots, records),
    free: Array.from({ length: capacity - slots.length }, (_, i) => slots.length + i),
  };
}

/** The squares of `length` slots, starting with slot `from`. */
function Squares(props: {
  state: Snapshot;
  from: number;
  length: number;
  columns: number;
}): ComponentChildren {
  const { state, from, length, columns } = props;
  const { sent, waiting, torn, unmeasured, free } = contents(state);
  const firstWaiting = waiting[0] ?? Infinity;
  const draw = (slots: readonly number[], shape: (x: number, y: number) => string): string =>
    path(
      slots.map((slot) => slot - from).filter((place) => place >= 0 && place < length),
      columns,
      shape,
    );
  return (
    <>
      <path className="free" d={draw(free, square(1))} />
      <path className="record" d={draw(sent, square(1))} />
      <path className="waiting" d={draw(waiting, square(2))} />
      <path
        className="unmeasured"
        d={draw(
          unmeasured.filter((slot) => slot < firstWaiting),
          dash,
        )}
      />
      <path
        className="unmeasured on-waiting"
        d={draw(
          unmeasured.filter((slot) => slot >= firstWaiting),
          dash,
        )}
      />
      <path className="torn" d={draw(torn, cross)} />
    </>
  );
}

/** The first slot of the row with the newest one. A full row stays until the next reading. */
export const rowStart = (used: number, length: number): number =>
  Math.floor(Math.max(used - 1, 0) / length) * length;

/** One row of the memory, for the logger in the drawing. */
export function MemoryRow(props: {
  state: Snapshot;
  length: number;
  transform: string;
}): ComponentChildren {
  const { state, length, transform } = props;
  const from = rowStart(state.slots.length, length);
  return (
    <g className="squares" transform={transform}>
      <Squares state={state} from={from} length={length} columns={length} />
    </g>
  );
}

export function Memory({ state }: { state: Snapshot }): ComponentChildren {
  const { capacity } = state;
  const { sent, waiting, torn, unmeasured, free } = contents(state);
  const height = Math.ceil(capacity / COLUMNS) * CELL;
  return (
    <section className="panel memory" aria-labelledby="memory-title">
      <h2 id="memory-title">Memory chip</h2>
      <p className="muted small">
        Each square is one record, and new ones are always added at the end. A record includes a
        checksum that also covers the record before it, so a half-written one gets noticed. When
        the load probe fails, the record is still whole. It says why there is no temperature.
      </p>
      <svg
        viewBox={`0 0 ${COLUMNS * CELL} ${height}`}
        role="img"
        aria-label="Map of the memory"
      >
        <Squares state={state} from={0} length={capacity} columns={COLUMNS} />
      </svg>
      <ul className="legend">
        <li className="record">{count(sent.length, "record")} sent</li>
        <li className="waiting">{waiting.length} waiting to be sent</li>
        <li className="unmeasured">{unmeasured.length} without a temperature</li>
        <li className="torn">
          {count(torn.length, "half-written, skipped", "half-written, skipped")}
        </li>
        <li className="free">{free.length.toLocaleString("en")} free</li>
      </ul>
    </section>
  );
}
