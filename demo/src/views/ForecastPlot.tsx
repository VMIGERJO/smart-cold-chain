import type { ComponentChildren } from "preact";
import { useEffect, useRef, useState } from "preact/hooks";
import { minuteOf, type Snapshot } from "../sim/station.ts";
import { FORECAST_MINUTES } from "../sim/types.ts";

/** An hour back and an hour ahead, so that now is in the middle. */
const BACK = 60;
const AHEAD = 60;
const HEIGHT = 190;
const TOP = 24;
const BOTTOM = HEIGHT - 24;
/** In hundredths of a degree, around the limits. */
const MARGIN = 150;

interface Point {
  /** From now, so negative for what is measured. */
  minute: number;
  load: number;
}

/** What was measured in the last hour. A new line starts after a minute without a reading. */
function measuredLines({ trip, records, minute: now }: Snapshot): Point[][] {
  const lines: Point[][] = [];
  let before: number | undefined;
  for (const record of records) {
    const minute = minuteOf(trip, record) - now;
    if (minute < -BACK || record.loadStatus !== 0) continue;
    if (before === undefined || minute - before > 1) lines.push([]);
    lines.at(-1)?.push({ minute, load: record.load });
    before = minute;
  }
  return lines;
}

/** The width in CSS pixels, so that the text keeps its size on every screen. */
function useWidth(): [{ current: HTMLDivElement | null }, number] {
  const box = useRef<HTMLDivElement>(null);
  const [width, setWidth] = useState(320);
  useEffect(() => {
    const element = box.current;
    if (!element) return;
    const size = new ResizeObserver(() => setWidth(element.clientWidth));
    size.observe(element);
    return () => size.disconnect();
  }, []);
  return [box, width];
}

/** The last hour as a line, the next one as dots, and the limits that matter. */
export function ForecastPlot({ state }: { state: Snapshot }): ComponentChildren {
  const [box, width] = useWidth();
  const { low, high } = state.trip;
  const lines = measuredLines(state);
  const ahead = (state.forecast ?? []).map((load, index) => ({
    minute: FORECAST_MINUTES[index] ?? 0,
    load,
  }));
  const loads = [...lines.flat(), ...ahead].map(({ load }) => load);
  const bottom = Math.min(low - MARGIN, ...loads.map((load) => load - 50));
  const top = Math.max(high + MARGIN, ...loads.map((load) => load + 50));
  const x = (minute: number): number => ((minute + BACK) / (BACK + AHEAD)) * (width - 16) + 8;
  const y = (load: number): number =>
    BOTTOM - ((load - bottom) / (top - bottom)) * (BOTTOM - TOP);
  const path = (points: readonly Point[]): string =>
    points
      .map(({ minute, load }, index) => `${index ? "L" : "M"}${x(minute)} ${y(load)}`)
      .join("");
  const last = lines.at(-1)?.at(-1);
  const now = last?.minute === 0 ? last : undefined;
  return (
    <div ref={box} className="forecast-plot">
      <svg
        width={width}
        height={HEIGHT}
        role="img"
        aria-label="Load temperature in the last hour, and the forecast for the next one"
      >
        <rect className="allowed" x="0" y={y(high)} width={width} height={y(low) - y(high)} />
        {[low, high].map((limit) => (
          <line key={limit} className="limit" x1="0" x2={width} y1={y(limit)} y2={y(limit)} />
        ))}
        <text x="8" y={y(high) - 6}>
          Limit {high / 100} °C
        </text>
        <text x="8" y={y(low) + 16}>
          Limit {low / 100} °C
        </text>
        <line className="now" x1={x(0)} x2={x(0)} y1={TOP - 4} y2={BOTTOM} />
        <text x={x(0) - 8} y="14" text-anchor="end">
          Measured
        </text>
        <text x={x(0) + 8} y="14">
          Predicted
        </text>
        {lines.map((line) => (
          <path key={line[0]?.minute} className="measured" d={path(line)} />
        ))}
        <path className="predicted" d={path(now ? [now, ...ahead] : ahead)} />
        {ahead.map(({ minute, load }) => (
          <circle
            key={minute}
            className={load < low || load > high ? "outside" : "inside"}
            cx={x(minute)}
            cy={y(load)}
            r="5"
          />
        ))}
        <text x="8" y={HEIGHT - 4}>
          1 h ago
        </text>
        <text x={x(0)} y={HEIGHT - 4} text-anchor="middle">
          now
        </text>
        <text x={width - 8} y={HEIGHT - 4} text-anchor="end">
          in 1 h
        </text>
      </svg>
    </div>
  );
}
