import type { Snapshot } from "../sim/station.ts";
import { Alarm, FORECAST_MINUTES } from "../sim/types.ts";

/** The forecast in one line. */
export function outlook(state: Snapshot): string {
  const { powered, forecast, modelDamaged, records, trip } = state;
  const { low, high } = trip;
  if (!powered) return "No forecast without power";
  if (modelDamaged) return "No forecast: damaged model";
  if (!forecast) return "No forecast at the moment";
  const alarm = records.at(-1)?.alarm;
  if (alarm === Alarm.tooWarm) return `Already above ${high / 100} °C`;
  if (alarm === Alarm.tooCold) return `Already below ${low / 100} °C`;
  const index = forecast.findIndex((load) => load < low || load > high);
  const first = forecast[index];
  if (first === undefined) return `Stays within ${low / 100} to ${high / 100} °C`;
  const side = first > high ? `Above ${high / 100}` : `Below ${low / 100}`;
  return `${side} °C within ${FORECAST_MINUTES[index]} min`;
}
