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
  noKey: 6,
  sealError: 7,
} as const;
export type SendStatus = (typeof SendStatus)[keyof typeof SendStatus];

/** The same numbers as Alarm in record.hpp. */
export const Alarm = { none: 0, tooCold: 1, tooWarm: 2, noReading: 3 } as const;
export type Alarm = (typeof Alarm)[keyof typeof Alarm];

/** The same numbers as Lid in record.hpp. Opened: at some moment since the reading before. */
export const Lid = { unknown: 0, closed: 1, opened: 2 } as const;
export type Lid = (typeof Lid)[keyof typeof Lid];

/** The same numbers as Warning in forecast.hpp. */
export const Warning = { none: 0, coldSoon: 1, warmSoon: 2 } as const;
export type Warning = (typeof Warning)[keyof typeof Warning];

/** The same moments as kForecastMinutes in forecast.hpp. */
export const FORECAST_MINUTES = [15, 30, 45, 60] as const;

/** The same numbers as Profile in alarm.hpp. */
export const Profile = { cold: 1, redCells: 2, platelets: 3 } as const;
export type Profile = (typeof Profile)[keyof typeof Profile];

/** The same limits as FindLimits in alarm.cpp, in hundredths of a degree Celsius. */
export const limitsOf: Record<Profile, { low: number; high: number }> = {
  [Profile.cold]: { low: 200, high: 800 },
  [Profile.redCells]: { low: 200, high: 600 },
  [Profile.platelets]: { low: 2000, high: 2400 },
};

/** What was agreed at the start of a trip. The limits are in hundredths of a degree Celsius. */
export interface Trip {
  number: number;
  started: number;
  profile: Profile;
  low: number;
  high: number;
}

/** The dots of the display, as in picture.hpp. */
export const SCREEN = { width: 168, height: 144 } as const;

/** What the device does to get attention. */
export interface Signals {
  sound: boolean;
  light: boolean;
  /** The first line on its display. */
  text: string;
  /** The whole display: SCREEN.height lines, the leftmost dot in the lowest bit, 1 is white. */
  screen: Uint8Array;
}

/** The original bytes of a trip, as the gateway received them. */
export interface TripBytes {
  trip: Uint8Array;
  records: Uint8Array[];
  /** For a record after missing ones: the hash that it is linked to. */
  gaps: [sequence: number, previous: Uint8Array][];
}

export interface Reading {
  /** Since 1970. */
  seconds: number;
  /** Hundredths of a degree Celsius. Meaningful only when the status is 0. */
  load: number;
  loadStatus: SensorStatus;
  /** The number of the calibration that corrected the load temperature, or 0. */
  loadCalibration: number;
  air: number;
  airStatus: SensorStatus;
  /** The alarm that was on after this reading. */
  alarm: Alarm;
  lid: Lid;
  /** The voltage of the battery pack in millivolts, or 0. */
  battery: number;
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
