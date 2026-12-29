import { Title } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import type { Modules } from "../sim/hardware.ts";
import { AlarmPanel } from "./AlarmPanel.tsx";
import { StatusBanner } from "./StatusBanner.tsx";
import { Calibration } from "./Calibration.tsx";
import { Chart } from "./Chart.tsx";
import { Diagram } from "./Diagram.tsx";
import { Controls } from "./Controls.tsx";
import { Forecast } from "./Forecast.tsx";
import { HundredCuts } from "./HundredCuts.tsx";
import { Memory } from "./Memory.tsx";
import { Parts } from "./Parts.tsx";
import { PracticeTrips } from "./PracticeTrips.tsx";
import { RadioLink } from "./RadioLink.tsx";
import { LastReadings } from "./LastReadings.tsx";
import { Report } from "./Report.tsx";
import { Trip } from "./Trip.tsx";
import { useStation } from "./use-station.ts";

export function App({ modules }: { modules: Modules }): ComponentChildren {
  const control = useStation(modules);
  const { state } = control;
  return (
    <>
      <Title title="Smart cold chain">
        A small logger in a cool box stores the temperature every minute and sends it on by
        radio. Its C++ code is compiled to{" "}
        <a href="https://developer.mozilla.org/en-US/docs/WebAssembly">WebAssembly</a> and runs
        here in your browser, with a simulated cool box, probes, memory chip and radio. An hour
        takes 15 seconds.
      </Title>
      <Diagram state={state} />
      <StatusBanner control={control} />
      <div className="split">
        <Controls control={control} />
        <Chart state={state} />
      </div>
      <Forecast control={control} />
      <div className="halves">
        <AlarmPanel control={control} />
        <Trip key={state.trip.number} control={control} />
      </div>
      <Report key={control.run} control={control} />
      <RadioLink control={control} />
      <Calibration control={control} />
      <Memory state={state} />
      <PracticeTrips modules={modules} />
      <div className="halves">
        <LastReadings trip={state.trip} records={state.records} />
        <HundredCuts modules={modules} />
      </div>
      <Parts />
    </>
  );
}
