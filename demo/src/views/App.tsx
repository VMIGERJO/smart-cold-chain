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
          A small logger travels in a cool box and stores the temperature every minute. This
          page runs the project’s own C++ code in your browser. The hardware around it is
          simulated: the cool box, the two probes and the memory chip. Four minutes pass every
          second.
        </p>
      </div>
      <Banner control={control} />
      <div className="split">
        <Controls control={control} />
        <Chart state={state} />
      </div>
      <div className="halves">
        <Memory state={state} />
        <LastReadings records={state.records} />
      </div>
      <HundredCuts modules={modules} />
      <Parts />
    </>
  );
}
