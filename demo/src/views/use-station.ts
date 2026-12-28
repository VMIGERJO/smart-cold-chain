import { useEffect, useState } from "preact/hooks";
import type { Modules } from "../sim/hardware.ts";
import { type Snapshot, Station } from "../sim/station.ts";

/** One simulated minute takes this long. */
const TICK_MS = 250;
/** Start with some history, so the chart is not empty. */
const HEAD_START_MINUTES = 60;

function start(modules: Modules): Station {
  const station = new Station(modules);
  for (let i = 0; i < HEAD_START_MINUTES; i++) station.step();
  return station;
}

export interface StationControl {
  state: Snapshot;
  running: boolean;
  setRunning: (running: boolean) => void;
  act: (action: (station: Station) => void) => void;
  startOver: () => void;
}

export function useStation(modules: Modules): StationControl {
  const [station, setStation] = useState(() => start(modules));
  const [state, setState] = useState(station.snapshot);
  const [running, setRunning] = useState(true);
  // With a full memory there may still be readings to send.
  const ticking = running && !(state.full && state.received === state.records.length);

  useEffect(() => {
    if (!ticking) return;
    const timer = setInterval(() => {
      station.step();
      setState(station.snapshot);
    }, TICK_MS);
    return () => clearInterval(timer);
  }, [station, ticking]);

  return {
    state,
    running,
    setRunning,
    act: (action) => {
      action(station);
      setState(station.snapshot);
    },
    startOver: () => {
      const fresh = start(modules);
      setStation(fresh);
      setState(fresh.snapshot);
      setRunning(true);
    },
  };
}
