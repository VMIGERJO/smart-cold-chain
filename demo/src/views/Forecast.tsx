import type { ComponentChildren } from "preact";
import { FORECAST_MINUTES, Warning } from "../sim/types.ts";
import type { StationControl } from "./use-station.ts";

/** Printed by `cold_chain_forecast compare --fresh`. */
const results: [what: string, line: string, model: string][] = [
  ["Broken limits, of 380, seen at least 30 minutes ahead", "333", "343"],
  ["False warnings", "123", "57"],
  ["Average error, one hour ahead", "0.20 °C", "0.12 °C"],
];

const warningText: Record<Warning, string> = {
  [Warning.none]: "None",
  [Warning.coldSoon]: "Too cold soon",
  [Warning.warmSoon]: "Too warm soon",
};

export function Forecast({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const { forecast, warning, modelDamaged, powered } = state;
  return (
    <section className="panel forecast-panel" aria-labelledby="forecast-title">
      <h2 id="forecast-title">Forecast</h2>
      <p>
        A small neural network in the logger looks at the last two hours and estimates how warm
        the load will be in the next one. If that crosses a limit, the display gives a warning.
        The network has 1,796 numbers and runs on{" "}
        <a href="https://ai.google.dev/edge/litert/microcontrollers/overview">
          LiteRT for Microcontrollers
        </a>
        , software made for small chips.
      </p>
      <dl className="results">
        {FORECAST_MINUTES.map((minutes, index) => {
          const celsius = forecast?.[index];
          return (
            <div key={minutes}>
              <dt>In {minutes} minutes</dt>
              <dd>{celsius === undefined ? "Unknown" : `${(celsius / 100).toFixed(1)} °C`}</dd>
            </div>
          );
        })}
        <div>
          <dt>Warning</dt>
          <dd>{warningText[warning]}</dd>
        </div>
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
