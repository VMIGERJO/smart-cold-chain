import type { ComponentChildren } from "preact";
import { FORECAST_MINUTES } from "../sim/types.ts";
import { ForecastPlot } from "./ForecastPlot.tsx";
import { outlook } from "./outlook.ts";
import type { StationControl } from "./use-station.ts";

/** Printed by `cold_chain_forecast compare --fresh`. */
const results: [what: string, line: string, model: string][] = [
  ["Broken limits, of 380, seen at least 30 minutes ahead", "333", "343"],
  ["False warnings", "123", "57"],
  ["Average error, one hour ahead", "0.20 °C", "0.12 °C"],
];

export function Forecast({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const { forecast, modelDamaged, powered, trip } = state;
  const isOutside = (load: number): boolean => load < trip.low || load > trip.high;
  return (
    <section className="panel forecast-panel" aria-labelledby="forecast-title">
      <h2 id="forecast-title">Early warning</h2>
      <p className="outlook">{outlook(state)}</p>
      <ForecastPlot state={state} />
      <dl className="ahead">
        {FORECAST_MINUTES.map((minutes, index) => {
          const load = forecast?.[index];
          return (
            <div key={minutes}>
              <dt>{minutes} min</dt>
              <dd className={load !== undefined && isOutside(load) ? "outside" : undefined}>
                {load === undefined ? "?" : `${(load / 100).toFixed(1)} °C`}
              </dd>
            </div>
          );
        })}
      </dl>
      <div className="row">
        <button
          type="button"
          disabled={!powered}
          onClick={() => act((station) => station.setModelDamaged(!modelDamaged))}
        >
          {modelDamaged ? "Repair the AI model" : "Damage the AI model"}
        </button>
        <span className="muted small">
          {modelDamaged
            ? "One byte is missing. The logger noticed, and works without a forecast. The alarm still sounds at a limit."
            : "The alarm doesn't use the forecast. Damage the model and open the lid to test that."}
        </span>
      </div>
    </section>
  );
}

/** What makes the forecast, and how it did on trips it had never seen. */
export function ForecastModel(): ComponentChildren {
  return (
    <section className="panel forecast-panel" aria-label="The AI model">
      <p>
        A small neural network in the logger looks at the last two hours and estimates how warm
        the load will be in the next one. If that crosses a limit, the display gives a warning.
        The network has 1,796 numbers and runs on{" "}
        <a href="https://ai.google.dev/edge/litert/microcontrollers/overview">
          LiteRT for Microcontrollers
        </a>
        , software made for small chips.
      </p>
      <table>
        <caption>
          Compared on 600 simulated trips that the model had never seen. The straight line
          continues the last 45 minutes.
        </caption>
        <thead>
          <tr>
            <th scope="col">Result</th>
            <th scope="col">Straight line</th>
            <th scope="col">AI model</th>
          </tr>
        </thead>
        <tbody>
          {results.map(([what, line, model]) => (
            <tr key={what}>
              <th scope="row">{what}</th>
              <td>{line}</td>
              <td>{model}</td>
            </tr>
          ))}
        </tbody>
      </table>
    </section>
  );
}
