import { Title } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import type { Modules } from "../sim/hardware.ts";
import { StatusBanner } from "./StatusBanner.tsx";
import { Calibration } from "./Calibration.tsx";
import { Chart } from "./Chart.tsx";
import { Controls } from "./Controls.tsx";
import { HundredCuts } from "./HundredCuts.tsx";
import { Memory } from "./Memory.tsx";
import { Parts } from "./Parts.tsx";
import { RadioLink } from "./RadioLink.tsx";
import { LastReadings } from "./LastReadings.tsx";
import { useStation } from "./use-station.ts";

export function App({ modules }: { modules: Modules }): ComponentChildren {
  const control = useStation(modules);
  const { state } = control;
  return (
    <>
      <Title title="Smart cold chain">
        A small logger in a cool box stores the temperature every minute and sends it on by
        radio. Here its C++ code runs in your browser, with a simulated cool box, probes, memory
        chip and radio. An hour takes 15 seconds.
      </Title>
      <StatusBanner control={control} />
      <div className="split">
        <Controls control={control} />
        <Chart state={state} />
      </div>
      <Calibration control={control} />
      <RadioLink control={control} />
      <Memory state={state} />
      <div className="halves">
        <LastReadings records={state.records} />
        <HundredCuts modules={modules} />
      </div>
      <Parts />
    </>
  );
}
