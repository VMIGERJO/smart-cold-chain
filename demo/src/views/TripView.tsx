import type { ComponentChildren } from "preact";
import { useMemo, useState } from "preact/hooks";
import { clock, dateTime, degrees } from "./format.ts";
import { TemperaturePlot, type Temperatures } from "./TemperaturePlot.tsx";
import type { TripData } from "./trip-data.ts";

const alarmText = {
  too_cold: "TOO COLD",
  too_warm: "TOO WARM",
  no_reading: "NO READING",
};

const orNone = (hundredths: number | null): string =>
  hundredths === null ? "No reading" : degrees(hundredths);

const duration = (seconds: number): string => clock(Math.round(seconds / 60));

function toTemperatures(trip: TripData): Temperatures {
  const minute = (seconds: number): number => (seconds - trip.started) / 60;
  const { alarms, silences, last } = trip.summary;
  // An empty point in every silence, so that the line does not cross it.
  const points = [
    ...trip.readings,
    ...silences.map(({ from }): TripData["readings"][number] => [from + 1, null, null]),
  ].toSorted(([a], [b]) => a - b);
  return {
    minutes: points.map(([seconds]) => minute(seconds)),
    load: points.map(([, load]) => load && load / 100),
    air: points.map(([, , air]) => air && air / 100),
    low: trip.low / 100,
    high: trip.high / 100,
    silences: silences.map(({ from, to }) => ({ from: minute(from), to: minute(to) })),
    alarms: alarms.map(({ from, to }) => ({
      from: minute(from),
      to: minute(to ?? last ?? from),
    })),
  };
}

function facts({ summary }: TripData): [string, string][] {
  const { battery_millivolts: battery, battery_low_since: lowSince } = summary;
  const measured = battery ? `${(battery / 1000).toFixed(2)} V` : "Not measured";
  return [
    ["Lowest", orNone(summary.lowest)],
    ["Highest", orNone(summary.highest)],
    ["Readings", summary.records.toLocaleString("en")],
    ["Missing records", summary.missing_records.toLocaleString("en")],
    ["Too cold", summary.readings_too_cold.toLocaleString("en")],
    ["Too warm", summary.readings_too_warm.toLocaleString("en")],
    ["Failed", summary.readings_failed.toLocaleString("en")],
    ["Not calibrated", summary.readings_not_calibrated.toLocaleString("en")],
    ...(battery === undefined
      ? []
      : [["Battery", lowSince ? `${measured}, low` : measured] satisfies [string, string]]),
  ];
}

interface Event {
  what: string;
  from: number;
  to: number | null;
}

function Events({ trip }: { trip: TripData }): ComponentChildren {
  const { alarms, silences, lid_openings: openings = [] } = trip.summary;
  const events: Event[] = [
    ...alarms.map(({ kind, from, to }) => ({ what: `ALARM: ${alarmText[kind]}`, from, to })),
    ...silences.map(({ from, to }) => ({ what: "No readings", from, to })),
    ...openings.map(({ from, to }) => ({ what: "Lid open", from, to })),
  ].toSorted((a, b) => a.from - b.from);
  if (events.length === 0)
    return <p>No alarms, no interruptions, and the lid stayed closed.</p>;
  return (
    <div className="wide">
      <table>
        <thead>
          <tr>
            <th scope="col">Event</th>
            <th scope="col">From</th>
            <th scope="col">Lasted</th>
          </tr>
        </thead>
        <tbody>
          {events.map(({ what, from, to }) => (
            <tr key={`${what} ${from}`}>
              <td>{what}</td>
              <td>{dateTime(from)}</td>
              <td>{to === null ? "Still on" : duration(to - from)}</td>
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}

function TripChart({ trip }: { trip: TripData }): ComponentChildren {
  const [hovered, setHovered] = useState<number>();
  const temperatures = useMemo(() => toTemperatures(trip), [trip]);
  const index = Math.min(hovered ?? Infinity, temperatures.minutes.length - 1);
  const reading = (value: number | null | undefined): string =>
    typeof value === "number" ? degrees(value * 100) : "no reading";
  return (
    <>
      <ul className="legend">
        <li className="load">Load: {reading(temperatures.load[index])}</li>
        <li className="air">Outside air: {reading(temperatures.air[index])}</li>
        <li className="limit">Limits</li>
        {temperatures.alarms.length > 0 && <li className="alarm">Alarm</li>}
        {temperatures.silences.length > 0 && <li className="off">No readings</li>}
      </ul>
      <TemperaturePlot temperatures={temperatures} onHover={setHovered} />
    </>
  );
}

/** One trip, as worked out by the gateway. The demo and the dashboard both show it. */
export function TripView({ trip }: { trip: TripData }): ComponentChildren {
  const { summary } = trip;
  return (
    <section className="panel trip-view" aria-labelledby={`trip-${trip.id}`}>
      <div className="chart-head">
        <h2 id={`trip-${trip.id}`}>
          Trip {trip.number}, {trip.low / 100} to {trip.high / 100} °C
        </h2>
        {trip.simulated && <strong className="tag">SIMULATED</strong>}
      </div>
      <p className="muted small">
        Device {trip.device}, started on {dateTime(trip.started)}
        {summary.clock_was_set ? "" : ". The clock of the device was not always set"}
      </p>
      <TripChart trip={trip} />
      <dl className="results">
        {facts(trip).map(([name, value]) => (
          <div key={name}>
            <dt>{name}</dt>
            <dd>{value}</dd>
          </div>
        ))}
      </dl>
      <h3>What happened</h3>
      <Events trip={trip} />
      {summary.mean_kinetic_temperature !== null && (
        <p className="small">
          Mean kinetic temperature, for information:{" "}
          <strong>{degrees(summary.mean_kinetic_temperature)}</strong>. Warm periods count for
          more in it than in an average. It never cancels an alarm.
        </p>
      )}
      <p className="small">
        Someone who is responsible for the load decides whether it can still be used.
      </p>
    </section>
  );
}
