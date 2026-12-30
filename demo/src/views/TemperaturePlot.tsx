import type { ComponentChildren } from "preact";
import { useEffect, useRef } from "preact/hooks";
import uPlot from "uplot";
import "uplot/dist/uPlot.min.css";

/** In minutes since the start of the trip. */
export interface Period {
  from: number;
  to: number;
}

/** One value for each point in time, in °C. A null breaks the line. */
export interface Temperatures {
  minutes: number[];
  load: (number | null)[];
  air: (number | null)[];
  /** What the AI model expects. */
  forecast?: (number | null)[];
  /** In °C. */
  low: number;
  high: number;
  /** Periods without readings. */
  silences: readonly Period[];
  alarms: readonly Period[];
}

const ALARM_HEIGHT = 8;

/** Reads a colour from the stylesheet, so the canvas follows light and dark. */
function colour(plot: uPlot, name: string): string {
  const probe = plot.root;
  probe.style.color = `var(${name})`;
  const value = getComputedStyle(probe).color;
  probe.style.color = "";
  return value;
}

/** Marks silences, alarms and limits, behind the lines. */
function drawMarks(plot: uPlot, { silences, alarms, low, high }: Temperatures): void {
  const { ctx, bbox } = plot;
  const ratio = uPlot.pxRatio;
  const place = ({ from, to }: Period): [left: number, width: number] => {
    const left = plot.valToPos(from, "x", true);
    return [left, Math.max(plot.valToPos(to, "x", true) - left, 2 * ratio)];
  };
  ctx.save();
  for (const silence of silences) {
    const [left, width] = place(silence);
    ctx.fillStyle = colour(plot, "--inset");
    ctx.fillRect(left, bbox.top, width, bbox.height);
    ctx.fillStyle = colour(plot, "--muted");
    ctx.fillRect(left, bbox.top, 2 * ratio, bbox.height);
  }
  ctx.fillStyle = colour(plot, "--danger");
  for (const alarm of alarms) {
    const [left, width] = place(alarm);
    ctx.fillRect(left, bbox.top, width, ALARM_HEIGHT * ratio);
  }
  ctx.strokeStyle = colour(plot, "--text");
  ctx.lineWidth = 1.5 * ratio;
  ctx.setLineDash([2 * ratio, 4 * ratio]);
  for (const limit of [low, high]) {
    const y = plot.valToPos(limit, "y", true);
    ctx.beginPath();
    ctx.moveTo(bbox.left, y);
    ctx.lineTo(bbox.left + bbox.width, y);
    ctx.stroke();
  }
  ctx.restore();
}

function options(
  shown: { current: Temperatures },
  onHover: (index: number | undefined) => void,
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
    height: 260,
    legend: { show: false },
    cursor: { y: false, drag: { x: false, y: false }, points: { size: 9 } },
    scales: {
      x: { time: false, range: (_plot, _min, max) => [0, Math.max(120, max)] },
      y: { range: (_plot, min, max) => [Math.min(0, min - 1), Math.max(25, max + 1)] },
    },
    axes: [
      {
        ...axis,
        incrs: [30, 60, 120, 240, 480, 960, 1440, 2880],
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
      {
        stroke: (plot) => colour(plot, "--data"),
        width: 2.5,
        dash: [2, 4],
        spanGaps: true,
        points: { show: false },
      },
    ],
    hooks: {
      drawAxes: [(plot) => drawMarks(plot, shown.current)],
      setCursor: [(plot) => onHover(plot.cursor.idx ?? undefined)],
    },
  };
}

/** A chart of one trip. The text around it is up to the page that uses it. */
export function TemperaturePlot({
  temperatures,
  onHover,
}: {
  temperatures: Temperatures;
  /** The place in `minutes` below the pointer. */
  onHover: (index: number | undefined) => void;
}): ComponentChildren {
  const box = useRef<HTMLDivElement>(null);
  const plot = useRef<uPlot>(undefined);
  const latest = useRef(temperatures);
  const hover = useRef(onHover);
  hover.current = onHover;

  useEffect(() => {
    const element = box.current;
    if (!element) return;
    const chart = new uPlot(
      options(latest, (index) => hover.current(index)),
      [[], [], [], []],
      element,
    );
    plot.current = chart;
    const redraw = (): void => chart.redraw(false);
    const size = new ResizeObserver(() =>
      chart.setSize({ width: element.clientWidth, height: element.clientHeight }),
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
    latest.current = temperatures;
    const { minutes, load, air, forecast } = temperatures;
    plot.current?.setData([minutes, load, air, forecast ?? minutes.map(() => null)]);
  }, [temperatures]);

  return <div ref={box} className="plot-box" />;
}
