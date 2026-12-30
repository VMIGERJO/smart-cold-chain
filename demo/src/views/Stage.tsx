import { type ComponentChildren, render } from "preact";
import { useEffect, useRef } from "preact/hooks";
import wide from "../diagram/cold-chain.svg?raw";
import phone from "../diagram/cold-chain-phone.svg?raw";
import { alarmState } from "./format.ts";
import { liveTexts } from "./live-texts.ts";
import { MemoryRow } from "./Memory.tsx";
import { message } from "./status.ts";
import type { StationControl } from "./use-station.ts";
import { areas, order, type Part, partNames, phoneAreas, type View } from "./views.ts";

const label = "The system. Select a part to open it.";
const withButtons = (svg: string, places: Record<Part, string>): string => {
  const buttons = order.map(
    (part) =>
      `<path class="hit" data-open="${part}" d="${places[part]}" tabindex="0" role="button" aria-label="${partNames[part]}"/>`,
  );
  return svg
    .replace("<svg ", `<svg role="group" aria-label="${label}" `)
    // The lines are for the website. Here the row of squares takes their place.
    .replace(/(<g data-name="memory">).*?(<\/g>)/s, "$1$2")
    .replace("</svg>", `${buttons.join("")}</svg>`);
};
/** Both are on the page and the style sheet shows one, so a screen reader finds only that one. */
const drawings = {
  __html: `<div class="wide">${withButtons(
    wide.replace('viewBox="0 0 1214 390"', 'viewBox="14 8 1200 378"'),
    areas,
  )}</div><div class="phone">${withButtons(phone, phoneAreas)}</div>`,
};

/** The row of squares in the logger. A phone has room for fewer. */
const rows = [
  { drawing: ".wide", length: 8, transform: "translate(364 252) scale(1.075)" },
  { drawing: ".phone", length: 5, transform: "translate(182 103) scale(1.2)" },
];

const partOf = (target: EventTarget | null): Part | undefined =>
  target instanceof Element
    ? ((target.getAttribute("data-open") as Part | null) ?? undefined)
    : undefined;

function Status({ control }: { control: StationControl }): ComponentChildren {
  const { state, act, startOver } = control;
  const { title, text, attention } = message(state);
  return (
    <section className={attention ? "status attention" : "status"} aria-label="Status">
      <p aria-live="polite">
        <strong>{title}</strong> <span>{text}</span>
      </p>
      {!state.powered && (
        <button type="button" onClick={() => act((station) => station.switchOn())}>
          Switch it on
        </button>
      )}
      {state.powered && state.full && (
        <button type="button" onClick={startOver}>
          Start over
        </button>
      )}
    </section>
  );
}

/** The drawing. It stays in view, and a click on a part opens it below. */
export function Stage(props: {
  control: StationControl;
  view: View;
  open: (view: View) => void;
}): ComponentChildren {
  const { control, view, open } = props;
  const { state } = control;
  const stage = useRef<HTMLDivElement>(null);
  const box = useRef<HTMLDivElement>(null);

  // The chart or map below takes the height that is left.
  useEffect(() => {
    const element = stage.current;
    if (!element) return;
    const size = new ResizeObserver(() =>
      document.documentElement.style.setProperty("--stage", `${element.offsetHeight}px`),
    );
    size.observe(element);
    return () => size.disconnect();
  }, []);

  useEffect(() => {
    for (const [name, text] of Object.entries(liveTexts(state))) {
      for (const element of box.current?.querySelectorAll(`[data-live="${name}"]`) ?? []) {
        element.textContent = text;
      }
    }
    for (const { drawing, length, transform } of rows) {
      const memory = box.current?.querySelector(`${drawing} [data-name="memory"]`);
      if (memory) {
        render(<MemoryRow state={state} length={length} transform={transform} />, memory);
      }
    }
  }, [state]);

  useEffect(() => {
    for (const part of box.current?.querySelectorAll(".hit") ?? []) {
      part.setAttribute("aria-pressed", String(part.getAttribute("data-open") === view));
    }
  }, [view]);

  // The parts come from the drawing's own file, so they get their events here.
  useEffect(() => {
    const strip = box.current;
    const choose = (event: Event): void => {
      const part = partOf(event.target);
      if (!part) return;
      event.preventDefault();
      open(part === view ? "overview" : part);
    };
    const press = (event: KeyboardEvent): void => {
      if (event.key === "Enter" || event.key === " ") choose(event);
    };
    strip?.addEventListener("click", choose);
    strip?.addEventListener("keydown", press);
    return () => {
      strip?.removeEventListener("click", choose);
      strip?.removeEventListener("keydown", press);
    };
  }, [view, open]);

  return (
    <div ref={stage} className="stage drawing">
      <div
        ref={box}
        className="strip"
        data-alarm={alarmState(state.signals)}
        data-lid={state.lidOpen ? "open" : "closed"}
        data-power={state.powered ? "on" : "off"}
        data-reach={state.outOfReach || !state.powered ? "no" : "yes"}
        data-probe={state.unplugged ? "unplugged" : "in"}
        dangerouslySetInnerHTML={drawings}
      />
      <Status control={control} />
    </div>
  );
}
