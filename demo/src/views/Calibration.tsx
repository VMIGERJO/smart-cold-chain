import type { ComponentChildren } from "preact";
import type { Snapshot } from "../sim/station.ts";
import { degrees } from "./format.ts";
import type { StationControl } from "./use-station.ts";

/** With a plus sign when above zero, so that a correction reads as one. */
const signed = (hundredths: number): string =>
  `${hundredths > 0 ? "+" : ""}${degrees(hundredths)}`;

function comparison(state: Snapshot): [string, string][] {
  const last = state.records.at(-1);
  if (!last || last.loadStatus !== 0 || state.realLoad === undefined) return [];
  return [
    ["Real load temperature", degrees(state.realLoad)],
    ["Stored by the device", degrees(last.load)],
    ["Difference", signed(last.load - state.realLoad)],
  ];
}

export function Calibration({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const { calibration, calibrationFailed, powered } = state;
  return (
    <section className="panel calibration" aria-labelledby="calibration-title">
      <div className="about">
        <div>
          <h2 id="calibration-title">Calibration</h2>
          <p>
            The simulated load probe reads about half a degree too high. To calibrate it, the
            demo holds it at three known temperatures. The device stores the differences and
            corrects every reading that follows.
          </p>
        </div>
        <button
          type="button"
          onClick={() => act((station) => station.calibrate())}
          disabled={!powered || !!calibration}
        >
          {calibration ? "Calibrated" : "Calibrate the probe"}
        </button>
      </div>
      <output className={calibrationFailed ? undefined : "muted small"}>
        {calibrationFailed
          ? "The probe gave no usable reading, so nothing was stored. Plug it in or remove the short, and try again."
          : "Only a simulation knows the real temperature. A real probe is compared with a reference thermometer."}
      </output>
      <dl className="results">
        {comparison(state).map(([name, value]) => (
          <div key={name}>
            <dt>{name}</dt>
            <dd>{value}</dd>
          </div>
        ))}
      </dl>
      {calibration && (
        <div className="wide">
          <table>
            <thead>
              <tr>
                <th scope="col">Known temperature</th>
                <th scope="col">Probe showed</th>
                <th scope="col">Correction</th>
              </tr>
            </thead>
            <tbody>
              {calibration.points.map(({ measured, reference }) => (
                <tr key={reference}>
                  <td>{degrees(reference)}</td>
                  <td>{degrees(measured)}</td>
                  <td>{signed(reference - measured)}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      )}
    </section>
  );
}
