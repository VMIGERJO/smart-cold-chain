/** What `view` in gateway/cold_chain_gateway/summary.py returns. Temperatures in hundredths. */
export interface TripData {
  id: string;
  number: number;
  device: string;
  profile: "cold" | "red_cells" | "platelets";
  low: number;
  high: number;
  started: number;
  simulated: boolean;
  interval: number;
  summary: {
    records: number;
    missing_records: number;
    first: number | null;
    last: number | null;
    clock_was_set: boolean;
    lowest: number | null;
    highest: number | null;
    readings_too_cold: number;
    readings_too_warm: number;
    readings_failed: number;
    readings_not_calibrated: number;
    mean_kinetic_temperature: number | null;
    alarms: { kind: "too_cold" | "too_warm" | "no_reading"; from: number; to: number | null }[];
    silences: { from: number; to: number }[];
    /** These three are missing for a logger with older firmware. */
    lid_openings?: { from: number; to: number }[];
    battery_millivolts?: number | null;
    battery_low_since?: number | null;
  };
  readings: [seconds: number, load: number | null, air: number | null][];
}

/** What a check of a report says. */
export type CheckResult =
  | { valid: true; made_at: number; signed_by: string; trip: TripData }
  | { valid: false; reason: string };
