import type { ComponentChildren } from "preact";
import { useMemo, useState } from "preact/hooks";
import { minuteOf, type Snapshot } from "../sim/station.ts";
import { Alarm, FORECAST_MINUTES, type StoredRecord } from "../sim/types.ts";
import { airText, clock, loadText } from "./format.ts";
import { type Period, TemperaturePlot, type Temperatures } from "./TemperaturePlot.tsx";

function alarmPeriods({ trip, records }: Snapshot): Period[] {
  const periods: Period[] = [];
  let before: StoredRecord | undefined;
  for (const record of records) {
    const minute = minuteOf(trip, record);
    const last = periods.at(-1);
    if (record.alarm !== Alarm.none) {
      if (last && before?.alarm === record.alarm) last.to = minute;
      else periods.push({ from: minute, to: minute });
    }
    before = record;
  }
  return periods;
}

/** One value for each minute. Minutes without a good reading stay empty, so the line breaks. */
function toTemperatures(state: Snapshot): Temperatures {
  const { trip } = state;
  const ahead = state.forecast ? (FORECAST_MINUTES.at(-1) ?? 0) : 0;
  const minutes = Array.from({ length: state.minute + ahead + 1 }, (_, minute) => minute);
  const load: (number | null)[] = minutes.map(() => null);
  const air: (number | null)[] = minutes.map(() => null);
  for (const record of state.records) {
    const minute = minuteOf(trip, record);
    if (record.loadStatus === 0) load[minute] = record.load / 100;
    if (record.airStatus === 0) air[minute] = record.air / 100;
  }
  const forecast: (number | null)[] = minutes.map(() => null);
  if (state.forecast) {
    forecast[state.minute] = load[state.minute] ?? null;
    for (const [index, celsius] of state.forecast.entries()) {
      forecast[state.minute + (FORECAST_MINUTES[index] ?? 0)] = celsius / 100;
    }
  }
  return {
    minutes,
    load,
    air,
    forecast,
    low: trip.low / 100,
    high: trip.high / 100,
    silences: state.outages.map(({ from, to }) => ({ from, to: to ?? state.minute })),
    alarms: alarmPeriods(state),
  };
}

export function Chart({ state }: { state: Snapshot }): ComponentChildren {
  const [hovered, setHovered] = useState<number>();
  const temperatures = useMemo(() => toTemperatures(state), [state]);
  const minute = Math.min(hovered ?? state.minute, state.minute);
  const record = state.records.findLast((r) => minuteOf(state.trip, r) === minute);
  return (
    <section className="panel chart" aria-label="Stored temperatures">
      <div className="chart-head">
        <h2>Stored temperatures</h2>
        <span className="muted small">After {clock(minute)}</span>
      </div>
      <ul className="legend">
        <li className="load">Load: {record ? loadText(record) : "no reading"}</li>
        <li className="air">Outside air: {record ? airText(record) : "no reading"}</li>
        {state.forecast && <li className="forecast">Forecast</li>}
        <li className="limit">Limits</li>
        {temperatures.alarms.length > 0 && <li className="alarm">Alarm</li>}
        {state.outages.length > 0 && <li className="off">Power off</li>}
      </ul>
      <TemperaturePlot temperatures={temperatures} onHover={setHovered} />
    </section>
  );
}
