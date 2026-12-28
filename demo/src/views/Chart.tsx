import type { ComponentChildren, RefObject } from "preact";
import { useEffect, useMemo, useRef, useState } from "preact/hooks";
import uPlot from "uplot";
import "uplot/dist/uPlot.min.css";
import type { Snapshot } from "../sim/station.ts";
import { airText, clock, loadText } from "./format.ts";

type Outages = Snapshot["outages"];

/** Reads a colour from the stylesheet, so the canvas follows light and dark. */
function colour(plot: uPlot, name: string): string {
  const probe = plot.root;
  probe.style.color = `var(${name})`;
  const value = getComputedStyle(probe).color;
  probe.style.color = "";
  return value;
}

/** Marks each period without power, behind the lines. */
function drawOutages(plot: uPlot, outages: Outages, minute: number): void {
  const { ctx, bbox } = plot;
  const ratio = uPlot.pxRatio;
  ctx.save();
  for (const { from, to } of outages) {
    const left = plot.valToPos(from, "x", true);
    const width = Math.max(plot.valToPos(to ?? minute, "x", true) - left, 2 * ratio);
    ctx.fillStyle = colour(plot, "--inset");
    ctx.fillRect(left, bbox.top, width, bbox.height);
    ctx.fillStyle = colour(plot, "--muted");
    ctx.fillRect(left, bbox.top, 2 * ratio, bbox.height);
  }
  ctx.restore();
}

function options(
  outages: { current: { outages: Outages; minute: number } },
  onHover: (minute: number | undefined) => void,
): uPlot.Options {
  const font = "13px Verdana, 'DejaVu Sans', sans-serif";
  const axis: uPlot.Axis = {
    font,
    stroke: (plot) => colour(plot, "--muted"),
    grid: { stroke: (plot) => colour(plot, "--line"), width: 1 },
    ticks: { show: false },
  };
  return {
    width: 600,
    height: 320,
    legend: { show: false },
    cursor: { y: false, drag: { x: false, y: false }, points: { size: 9 } },
    scales: {
      x: { time: false, range: (_plot, _min, max) => [0, Math.max(120, max)] },
      y: { range: [0, 25] },
    },
    axes: [
      {
        ...axis,
        incrs: [30, 60, 120, 240, 480, 960],
        space: 60,
        values: (_plot, ticks) => ticks.map((m) => (m % 60 ? "" : `${m / 60} h`)),
      },
      { ...axis, size: 56, values: (_plot, ticks) => ticks.map((t) => `${t} °C`) },
    ],
    series: [
      {},
      { stroke: (plot) => colour(plot, "--data"), width: 2.5, points: { show: false } },
      {
        stroke: (plot) => colour(plot, "--second"),
        width: 2,
        dash: [7, 5],
        points: { show: false },
      },
    ],
    hooks: {
      drawAxes: [(plot) => drawOutages(plot, outages.current.outages, outages.current.minute)],
      setCursor: [(plot) => onHover(plot.cursor.idx ?? undefined)],
    },
  };
}

/** One value for each minute. Minutes without a good reading stay empty, so the line breaks. */
function toData(state: Snapshot): uPlot.AlignedData {
  const minutes = Array.from({ length: state.minute + 1 }, (_, minute) => minute);
  const load: (number | null)[] = minutes.map(() => null);
  const air: (number | null)[] = minutes.map(() => null);
  for (const record of state.records) {
    const minute = record.seconds / 60;
    if (record.loadStatus === 0) load[minute] = record.load / 100;
    if (record.airStatus === 0) air[minute] = record.air / 100;
  }
  return [minutes, load, air];
}

function usePlot(state: Snapshot): {
  box: RefObject<HTMLDivElement | null>;
  hovered: number | undefined;
} {
  const box = useRef<HTMLDivElement>(null);
  const plot = useRef<uPlot>(undefined);
  const latest = useRef({ outages: state.outages, minute: state.minute });
  const [hovered, setHovered] = useState<number>();
  const data = useMemo(() => toData(state), [state]);

  useEffect(() => {
    const element = box.current;
    if (!element) return;
    const chart = new uPlot(options(latest, setHovered), [[], [], []], element);
    plot.current = chart;
    const redraw = (): void => chart.redraw(false);
    const size = new ResizeObserver(() =>
      chart.setSize({ width: element.clientWidth, height: 320 }),
    );
    size.observe(element);
    const theme = new MutationObserver(redraw);
    theme.observe(document.documentElement, { attributeFilter: ["data-theme"] });
    const system = matchMedia("(prefers-color-scheme: dark)");
    system.addEventListener("change", redraw);
    return () => {
      size.disconnect();
      theme.disconnect();
      system.removeEventListener("change", redraw);
      chart.destroy();
    };
  }, []);

  useEffect(() => {
    latest.current = { outages: state.outages, minute: state.minute };
    plot.current?.setData(data);
  }, [data, state]);

  return { box, hovered };
}

export function Chart({ state }: { state: Snapshot }): ComponentChildren {
  const { box, hovered } = usePlot(state);
  const minute = hovered ?? state.minute;
  const record = state.records.findLast((r) => r.seconds === minute * 60);
  return (
    <section className="panel chart" aria-label="Stored temperatures">
      <div className="chart-head">
        <h2>Stored temperatures</h2>
        <span className="muted small">After {clock(minute)}</span>
      </div>
      <ul className="legend">
        <li className="load">Load: {record ? loadText(record) : "no reading"}</li>
        <li className="air">Air: {record ? airText(record) : "no reading"}</li>
        {state.outages.length > 0 && <li className="off">Power off</li>}
      </ul>
      <div ref={box} />
    </section>
  );
}
