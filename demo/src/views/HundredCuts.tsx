import type { ComponentChildren } from "preact";
import { useEffect, useRef, useState } from "preact/hooks";
import type { Modules } from "../sim/hardware.ts";
import { type CutProgress, cutPowerAtRandom } from "../sim/hundred-cuts.ts";

const CUTS = 100;

const facts = (progress: CutProgress): [string, number][] => [
  ["Power cuts", progress.cuts],
  ["Confirmed records", progress.confirmed],
  ["Half-written, skipped", progress.halfWrites],
  ["Confirmed records lost", progress.lost],
];

export function HundredCuts({ modules }: { modules: Modules }): ComponentChildren {
  const [progress, setProgress] = useState<CutProgress>();
  const [busy, setBusy] = useState(false);
  const timer = useRef<ReturnType<typeof setTimeout>>(undefined);
  useEffect(() => () => clearTimeout(timer.current), []);

  const start = (): void => {
    const run = cutPowerAtRandom(modules, CUTS);
    // One cut at a time, so the page keeps responding.
    const next = (): void => {
      const { value } = run.next();
      if (!value) {
        setBusy(false);
        return;
      }
      setProgress(value);
      timer.current = setTimeout(next, 0);
    };
    setBusy(true);
    next();
  };

  return (
    <section className="panel hundred" aria-labelledby="hundred-title">
      <div className="about">
        <div>
          <h2 id="hundred-title">A hundred power cuts in a row</h2>
          <p>
            This starts a second simulated device and cuts its power at 100 random moments,
            checking after each cut that every stored record can still be read. The same test
            runs whenever the code changes.
          </p>
        </div>
        <button type="button" onClick={start} disabled={busy}>
          {busy ? "Running" : "Run the test"}
        </button>
      </div>
      {progress && (
        <dl className="results">
          {facts(progress).map(([name, value]) => (
            <div key={name}>
              <dt>{name}</dt>
              <dd>{value.toLocaleString("en")}</dd>
            </div>
          ))}
        </dl>
      )}
    </section>
  );
}
