import { type Reading, type Signals, statusText } from "../sim/types.ts";

/** Hundredths of a degree as text, such as "5.44 °C". */
export const degrees = (hundredths: number): string => `${(hundredths / 100).toFixed(2)} °C`;

export const loadText = (reading: Reading): string =>
  reading.loadStatus === 0 ? degrees(reading.load) : statusText[reading.loadStatus];

export const airText = (reading: Reading): string =>
  reading.airStatus === 0 ? degrees(reading.air) : statusText[reading.airStatus];

/** Minutes since the start, such as "2 h 05". */
export const clock = (minutes: number): string =>
  `${Math.floor(minutes / 60)} h ${String(Math.floor(minutes % 60)).padStart(2, "0")}`;

/** Such as "15 Jan 2027, 08:00 UTC". */
export const dateTime = (seconds: number): string =>
  `${new Date(seconds * 1000).toLocaleString("en-GB", {
    timeZone: "UTC",
    day: "numeric",
    month: "short",
    year: "numeric",
    hour: "2-digit",
    minute: "2-digit",
  })} UTC`;

export const count = (n: number, one: string, many = `${one}s`): string =>
  `${n.toLocaleString("en")} ${n === 1 ? one : many}`;

/** How the bell in the drawing looks. It rings while the buzzer of the logger sounds. */
export const alarmState = (signals: Signals | undefined): "off" | "ringing" | "silenced" => {
  if (!signals?.light) return "off";
  return signals.sound ? "ringing" : "silenced";
};
