import type { ComponentChildren } from "preact";
import { minuteOf } from "../sim/station.ts";
import type { Lid, StoredRecord, Trip } from "../sim/types.ts";
import { airText, clock, loadText } from "./format.ts";

const lidText: Record<Lid, string> = { 0: "Unknown", 1: "Closed", 2: "Open" };

export function LastReadings({
  trip,
  records,
}: {
  trip: Trip;
  records: readonly StoredRecord[];
}): ComponentChildren {
  return (
    <section className="panel readings" aria-labelledby="readings-title">
      <h2 id="readings-title">Last readings</h2>
      <p className="muted small">
        If a probe fails, you see the reason here instead of a temperature.
      </p>
      <div className="wide">
        <table>
          <thead>
            <tr>
              <th scope="col">Record</th>
              <th scope="col">Time</th>
              <th scope="col">Load</th>
              <th scope="col">Outside air</th>
              <th scope="col">Lid</th>
              <th scope="col">Calibrated</th>
            </tr>
          </thead>
          <tbody>
            {records
              .slice(-8)
              .toReversed()
              .map((record) => (
                <tr key={record.sequence}>
                  <td>{record.sequence + 1}</td>
                  <td>{clock(minuteOf(trip, record))}</td>
                  <td>{loadText(record)}</td>
                  <td>{airText(record)}</td>
                  <td>{lidText[record.lid]}</td>
                  <td>{record.loadCalibration ? "Yes" : "No"}</td>
                </tr>
              ))}
          </tbody>
        </table>
      </div>
    </section>
  );
}
