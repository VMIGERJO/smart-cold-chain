import type { ComponentChildren } from "preact";
import { dateTime } from "./format.ts";
import type { CheckResult } from "./trip-data.ts";

/** What a check of a report found, in words. */
export function Checked({ result }: { result: CheckResult }): ComponentChildren {
  if (!result.valid) {
    return (
      <output className="checked wrong">
        <strong>NOT VALID.</strong> {result.reason}
      </output>
    );
  }
  const { trip, made_at: madeAt, signed_by: signedBy } = result;
  return (
    <output className="checked">
      <strong>VALID.</strong> Trip {trip.number} with {trip.summary.records} readings, signed on{" "}
      {dateTime(madeAt)} with key {signedBy.slice(0, 16)}.
    </output>
  );
}

export function download(report: string, tripNumber: number): void {
  const link = document.createElement("a");
  link.href = URL.createObjectURL(new Blob([report], { type: "application/json" }));
  link.download = `trip-${tripNumber}-report.json`;
  link.click();
  URL.revokeObjectURL(link.href);
}
