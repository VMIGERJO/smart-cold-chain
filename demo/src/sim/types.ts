/** The same numbers as SensorStatus in record.hpp. */
export type SensorStatus = 0 | 1 | 2 | 3 | 4;

export interface Reading {
  seconds: number;
  /** Hundredths of a degree Celsius. Meaningful only when the status is 0. */
  load: number;
  loadStatus: SensorStatus;
  air: number;
  airStatus: SensorStatus;
}

export interface StoredRecord extends Reading {
  sequence: number;
}

export const statusText: Record<SensorStatus, string> = {
  0: "Ok",
  1: "No answer",
  2: "Out of range",
  3: "Damaged answer",
  4: "Not measured",
};
