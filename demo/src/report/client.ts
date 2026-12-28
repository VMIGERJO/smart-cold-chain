import type { TripBytes } from "../sim/types.ts";
import type { CheckResult } from "../views/trip-data.ts";
import type { Request } from "./worker.ts";

/** Compressed, as a browser downloads it: Python itself and its standard library. */
export const DOWNLOAD_MB = 6;

let worker: Worker | undefined;
let last = 0;

/** The first request starts Python, which downloads it. */
function ask(request: Request): Promise<unknown> {
  worker ??= new Worker(new URL("worker.ts", import.meta.url), { type: "module" });
  const python = worker;
  const id = ++last;
  return new Promise((resolve, reject) => {
    const stop = (): void => {
      python.removeEventListener("message", onMessage);
      python.removeEventListener("error", onError);
    };
    const fail = (reason: string): void => {
      stop();
      // The next try starts again.
      python.terminate();
      if (worker === python) worker = undefined;
      reject(new Error(reason));
    };
    const onMessage = ({
      data,
    }: MessageEvent<{ id: number; answer?: unknown; error?: string }>): void => {
      if (data.id !== id) return;
      if (data.error !== undefined) {
        fail(data.error);
        return;
      }
      stop();
      resolve(data.answer);
    };
    const onError = (): void => fail("Python could not start");
    python.addEventListener("message", onMessage);
    python.addEventListener("error", onError);
    python.postMessage({ id, request }, []);
  });
}

export const makeReport = async (bytes: TripBytes, madeAt: number): Promise<string> =>
  (await ask({ make: { bytes, madeAt } })) as string;

export const checkReport = async (text: string): Promise<CheckResult> =>
  (await ask({ check: text })) as CheckResult;
