import type { ComponentChildren } from "preact";
import { useState } from "preact/hooks";
import { checkReport, DOWNLOAD_MB, makeReport } from "../report/client.ts";
import { tamper, type Tampered } from "../report/tamper.ts";
import { Checked, download } from "./Checked.tsx";
import { degrees } from "./format.ts";
import type { CheckResult } from "./trip-data.ts";
import { TripView } from "./TripView.tsx";
import type { StationControl } from "./use-station.ts";

interface Made {
  text: string;
  result: CheckResult;
}

type Busy = "make" | "tamper" | undefined;

function Changed({
  change,
  result,
}: {
  change: Tampered;
  result: CheckResult;
}): ComponentChildren {
  return (
    <>
      <p>
        The warmest reading in a copy of the report went from {degrees(change.before)} to{" "}
        {degrees(change.after)}. The same check on that copy:
      </p>
      <Checked result={result} />
    </>
  );
}

/** What someone can do with a report. */
function Actions(props: { made: Made; busy: Busy; onChange: () => void }): ComponentChildren {
  const { text, result } = props.made;
  if (!result.valid) return null;
  return (
    <div className="row">
      <button
        type="button"
        className="quiet"
        onClick={() => download(text, result.trip.number)}
      >
        Download the report
      </button>
      <button type="button" className="quiet" onClick={props.onChange} disabled={!!props.busy}>
        Change one temperature in a copy
      </button>
    </div>
  );
}

export function Report({ control }: { control: StationControl }): ComponentChildren {
  const [busy, setBusy] = useState<Busy>();
  const [failed, setFailed] = useState(false);
  const [made, setMade] = useState<Made>();
  const [changed, setChanged] = useState<{ change: Tampered; result: CheckResult }>();
  const arrived = control.state.received > 0;

  const during = async (what: Busy, work: () => Promise<void>): Promise<void> => {
    setBusy(what);
    setFailed(false);
    try {
      await work();
    } catch (error) {
      console.error(error);
      setFailed(true);
    }
    setBusy(undefined);
  };
  const make = (): Promise<void> =>
    during("make", async () => {
      const { bytes, now } = control.forReport();
      if (!bytes) return;
      const text = await makeReport(bytes, now);
      setMade({ text, result: await checkReport(text) });
      setChanged(undefined);
    });
  const change = (text: string): Promise<void> =>
    during("tamper", async () => {
      const copy = tamper(text);
      setChanged({ change: copy, result: await checkReport(copy.text) });
    });

  const trip = made?.result.valid ? made.result.trip : undefined;
  return (
    <>
      <section className="panel report" aria-labelledby="report-title">
        <div className="about">
          <div>
            <h2 id="report-title">Signed report</h2>
            <p>
              The gateway can export a trip as a file with a digital signature. Anyone with its
              public key can check that no reading was changed or left out. This part is written
              in Python and runs in your browser with{" "}
              <a href="https://pyodide.org/en/stable/">Pyodide</a>, which is Python compiled to
              WebAssembly. The first report downloads it, about {DOWNLOAD_MB} MB.
            </p>
          </div>
          <button type="button" onClick={() => void make()} disabled={!!busy || !arrived}>
            {busy === "make" ? "Working on it" : "Make a signed report"}
          </button>
        </div>
        {failed && (
          <output>The report could not be made. Check your connection and try again.</output>
        )}
        {made && <Checked result={made.result} />}
        {made && <Actions made={made} busy={busy} onChange={() => void change(made.text)} />}
        {changed && <Changed {...changed} />}
        <p className="muted small">
          The signing key of this demo is made on this page and disappears when you close it.
        </p>
      </section>
      {trip && <TripView trip={trip} />}
    </>
  );
}
