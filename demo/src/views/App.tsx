import type { ComponentChildren } from "preact";
import type { Modules } from "../sim/hardware.ts";
import { Banner } from "./Banner.tsx";
import { Chart } from "./Chart.tsx";
import { Controls } from "./Controls.tsx";
import { HundredCuts } from "./HundredCuts.tsx";
import { Memory } from "./Memory.tsx";
import { Parts } from "./Parts.tsx";
import { LastReadings } from "./LastReadings.tsx";
import { useStation } from "./use-station.ts";

export function App({ modules }: { modules: Modules }): ComponentChildren {
  const control = useStation(modules);
  const { state } = control;
  return (
    <>
      <div className="title">
        <h1>Smart cold chain</h1>
        <p>
          A small logger in a cool box stores the temperature every minute. Here its C++ code
          runs in your browser, with a simulated cool box, probes and memory chip. An hour takes
          15 seconds.
        </p>
      </div>
      <Banner control={control} />
      <div className="split">
        <Controls control={control} />
        <Chart state={state} />
      </div>
      <Memory state={state} />
      <div className="halves">
        <LastReadings records={state.records} />
        <HundredCuts modules={modules} />
      </div>
      <Parts />
    </>
  );
}
