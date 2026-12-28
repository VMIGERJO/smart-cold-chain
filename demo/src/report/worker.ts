// Python runs beside the page, so that the simulation does not stop while it works.
import type { TripBytes } from "../sim/types.ts";
import { type Office, openOffice } from "./office.ts";

export type Request = { make: { bytes: TripBytes; madeAt: number } } | { check: string };

let office: Promise<Office> | undefined;

self.addEventListener("message", ({ data }: MessageEvent<{ id: number; request: Request }>) => {
  const { id, request } = data;
  void (async () => {
    try {
      const { makeReport, checkReport } = await (office ??= openOffice(PYODIDE_URL));
      const answer =
        "make" in request
          ? makeReport(request.make.bytes, request.make.madeAt)
          : checkReport(request.check);
      self.postMessage({ id, answer }, {});
    } catch (error) {
      self.postMessage({ id, error: String(error) }, {});
    }
  })();
});
