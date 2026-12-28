/** The same numbers as SensorStatus in record.hpp. */
export type SensorStatus = 0 | 1 | 2 | 3 | 4;

/** The same numbers as SendStatus in record_sender.hpp. */
export const SendStatus = {
  upToDate: 0,
  noAnswer: 1,
  noAirtime: 2,
  disagrees: 3,
  radioError: 4,
  logError: 5,
} as const;
export type SendStatus = (typeof SendStatus)[keyof typeof SendStatus];

export interface Reading {
  seconds: number;
  /** Hundredths of a degree Celsius. Meaningful only when the status is 0. */
  load: number;
  loadStatus: SensorStatus;
  /** The number of the calibration that corrected the load temperature, or 0. */
  loadCalibration: number;
  air: number;
  airStatus: SensorStatus;
}

export interface StoredRecord extends Reading {
  sequence: number;
}

/** Both in hundredths of a degree Celsius. */
export interface CalibrationPoint {
  measured: number;
  reference: number;
}

export interface Calibration {
  number: number;
  points: readonly CalibrationPoint[];
}

export const statusText: Record<SensorStatus, string> = {
  0: "Ok",
  1: "No answer",
  2: "Out of range",
  3: "Damaged answer",
  4: "Not measured",
};
