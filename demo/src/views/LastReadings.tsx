import type { ComponentChildren } from "preact";
import type { StoredRecord } from "../sim/types.ts";
import { airText, clock, loadText } from "./format.ts";

export function LastReadings({
  records,
}: {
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
              <th scope="col">Air</th>
              <th scope="col">Load corrected</th>
            </tr>
          </thead>
          <tbody>
            {records
              .slice(-8)
              .toReversed()
              .map((record) => (
                <tr key={record.sequence}>
                  <td>{record.sequence + 1}</td>
                  <td>{clock(record.seconds / 60)}</td>
                  <td>{loadText(record)}</td>
                  <td>{airText(record)}</td>
                  <td>{record.loadCalibration ? "Yes" : "No"}</td>
                </tr>
              ))}
          </tbody>
        </table>
      </div>
    </section>
  );
}
