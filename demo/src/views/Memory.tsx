import type { ComponentChildren } from "preact";
import type { Slot, Snapshot } from "../sim/station.ts";
import type { StoredRecord } from "../sim/types.ts";
import { count } from "./format.ts";

const COLUMNS = 64;
const CELL = 10;

/** One path for all squares of a kind, because a thousand elements would be slow. */
function squares(slots: readonly number[], inset: number): string {
  const side = CELL - 2 * inset;
  return slots
    .map((slot) => {
      const x = (slot % COLUMNS) * CELL + inset;
      const y = Math.floor(slot / COLUMNS) * CELL + inset;
      return `M${x} ${y}h${side}v${side}h${-side}z`;
    })
    .join("");
}

/** A half-written slot is an empty square with a stripe, so it does not depend on colour. */
function crosses(slots: readonly number[]): string {
  return slots
    .map((slot) => {
      const x = (slot % COLUMNS) * CELL;
      const y = Math.floor(slot / COLUMNS) * CELL;
      return `M${x + 2} ${y + 2}l6 6M${x + 8} ${y + 2}l-6 6`;
    })
    .join("");
}

/** A dash across the square, for a whole record without a load temperature. */
const dashes = (slots: readonly number[]): string =>
  slots
    .map((slot) => {
      const x = (slot % COLUMNS) * CELL;
      const y = Math.floor(slot / COLUMNS) * CELL;
      return `M${x + 2.5} ${y + 5}h5`;
    })
    .join("");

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

export function Memory({ state }: { state: Snapshot }): ComponentChildren {
  const { slots, capacity, received, records } = state;
  const having = (kind: Slot): number[] => slots.flatMap((s, i) => (s === kind ? [i] : []));
  const stored = having("record");
  const torn = having("torn");
  const unmeasured = withoutTemperature(slots, records);
  const firstWaiting = stored[received] ?? Infinity;
  const free = Array.from({ length: capacity - slots.length }, (_, i) => slots.length + i);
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
        <path className="free" d={squares(free, 1)} />
        <path className="record" d={squares(stored.slice(0, received), 1)} />
        <path className="waiting" d={squares(stored.slice(received), 2)} />
        <path
          className="unmeasured"
          d={dashes(unmeasured.filter((slot) => slot < firstWaiting))}
        />
        <path
          className="unmeasured on-waiting"
          d={dashes(unmeasured.filter((slot) => slot >= firstWaiting))}
        />
        <path className="torn" d={crosses(torn)} />
      </svg>
      <ul className="legend">
        <li className="record">{count(received, "record")} sent</li>
        <li className="waiting">{stored.length - received} waiting to be sent</li>
        <li className="unmeasured">{unmeasured.length} without a temperature</li>
        <li className="torn">
          {count(torn.length, "half-written, skipped", "half-written, skipped")}
        </li>
        <li className="free">{free.length.toLocaleString("en")} free</li>
      </ul>
    </section>
  );
}
