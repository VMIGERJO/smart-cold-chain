import { Title } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import { useEffect, useRef, useState } from "preact/hooks";
import type { Modules } from "../sim/hardware.ts";
import { Chart } from "./Chart.tsx";
import { Details } from "./Details.tsx";
import { Folded } from "./Folded.tsx";
import { Parts } from "./Parts.tsx";
import { Report } from "./Report.tsx";
import { Stage } from "./Stage.tsx";
import { Try } from "./Try.tsx";
import { useStation } from "./use-station.ts";
import { order, type Part, partNames, type View, viewOf } from "./views.ts";

/** From one part to the next, for someone who wants to see them all. */
function Path({ view, open }: { view: Part; open: (view: View) => void }): ComponentChildren {
  const next = order[order.indexOf(view) + 1];
  return (
    <nav className="path" aria-label="Parts">
      <button type="button" className="quiet" onClick={() => open("overview")}>
        ← Overview
      </button>
      {next && (
        <button type="button" className="quiet" onClick={() => open(next)}>
          Next: {partNames[next]} →
        </button>
      )}
    </nav>
  );
}

export function App({ modules }: { modules: Modules }): ComponentChildren {
  const control = useStation(modules);
  const { state } = control;
  const [view, setView] = useState<View>(() => viewOf(location.hash));
  const [look, setLook] = useState<Part>();
  const top = useRef<HTMLDivElement>(null);

  useEffect(() => {
    const follow = (): void => {
      setLook(undefined);
      setView(viewOf(location.hash));
    };
    addEventListener("hashchange", follow);
    return () => removeEventListener("hashchange", follow);
  }, []);

  const open = (next: View): void => {
    setLook(undefined);
    setView(next);
    location.hash = next;
    top.current?.scrollIntoView();
  };

  return (
    <>
      <Title title="Smart cold chain">
        A small logger in a cool box stores the temperature every minute and sends it on by
        radio. Its C++ code runs here in your browser, compiled to{" "}
        <a href="https://developer.mozilla.org/en-US/docs/WebAssembly">WebAssembly</a>. The
        hardware is simulated, and an hour takes 15 seconds.
      </Title>
      <div ref={top} className="top-of-stage" />
      <Stage control={control} view={view} look={look} open={open} />
      <div className="opened">
        {view === "overview" ? (
          <>
            <Try control={control} onLook={setLook} />
            <Chart state={state} />
          </>
        ) : (
          <Path view={view} open={open} />
        )}
        {view !== "overview" && <Details view={view} control={control} modules={modules} />}
        {/* Stays on the page, so that a finished report is still there on the way back. */}
        <div className="opened" hidden={view !== "report"}>
          <Report key={control.run} control={control} />
        </div>
        {view === "overview" && (
          <Folded title="What is built so far, and what is simulated">
            <Parts />
          </Folded>
        )}
      </div>
    </>
  );
}
