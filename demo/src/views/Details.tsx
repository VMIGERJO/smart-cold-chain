import { Folded } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import type { Modules } from "../sim/hardware.ts";
import { AlarmPanel } from "./AlarmPanel.tsx";
import { Battery } from "./Battery.tsx";
import { Calibration } from "./Calibration.tsx";
import { Chart } from "./Chart.tsx";
import { CoolBox } from "./CoolBox.tsx";
import { Faults } from "./Faults.tsx";
import { Forecast, ForecastModel } from "./Forecast.tsx";
import { Hardware } from "./Hardware.tsx";
import { HundredCuts } from "./HundredCuts.tsx";
import { Intruder } from "./Intruder.tsx";
import { LastReadings } from "./LastReadings.tsx";
import { Memory } from "./Memory.tsx";
import { PracticeTrips } from "./PracticeTrips.tsx";
import { RadioLink } from "./RadioLink.tsx";
import { Try } from "./Try.tsx";
import type { StationControl } from "./use-station.ts";
import type { Part } from "./views.ts";

/** What opens below the drawing for each part, except the report. That one stays on the page. */
export function Details({
  view,
  control,
  modules,
}: {
  view: Part;
  control: StationControl;
  modules: Modules;
}): ComponentChildren {
  const { state } = control;
  switch (view) {
    case "box":
      return <CoolBox control={control} />;
    case "probe":
      return (
        <>
          <Calibration control={control} />
          <Faults control={control} />
        </>
      );
    case "logger":
      return (
        <>
          <Memory state={state} />
          <Battery control={control} />
          <HundredCuts modules={modules} />
          <Folded title="Hardware: parts and wiring">
            <Hardware />
          </Folded>
        </>
      );
    case "forecast":
      return (
        <>
          <Forecast control={control} />
          <Folded title="How the forecast works">
            <ForecastModel />
          </Folded>
          <Folded title="Trips the model learned from">
            <PracticeTrips modules={modules} />
          </Folded>
        </>
      );
    case "radio":
      return (
        <>
          <RadioLink control={control} />
          <Intruder control={control} />
        </>
      );
    case "dashboard":
      return (
        <>
          <div className="beside">
            <Try control={control} />
            <Chart state={state} />
          </div>
          <LastReadings trip={state.trip} records={state.records} />
        </>
      );
    case "alarm":
      return <AlarmPanel control={control} />;
    case "report":
      return null;
  }
}
