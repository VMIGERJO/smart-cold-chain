import type { ComponentChildren } from "preact";
import { useEffect, useRef } from "preact/hooks";
import wide from "../diagram/cold-chain.svg?raw";
import { alarmState } from "./format.ts";
import { liveTexts } from "./live-texts.ts";
import { message } from "./status.ts";
import type { StationControl } from "./use-station.ts";
import { areas, order, type Part, partNames, type View } from "./views.ts";

const buttons = order
  .map(
    (part) =>
      `<path class="hit" data-open="${part}" d="${areas[part]}" tabindex="0" role="button" aria-label="${partNames[part]}"/>`,
  )
  .join("");
const drawing = {
  __html: wide
    .replace(
      'viewBox="0 0 1214 390"',
      'viewBox="14 8 1200 378" role="group" aria-label="The system. Select a part to open it."',
    )
    .replace("</svg>", `${buttons}</svg>`),
};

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
  /** The part to bring into view on a narrow screen. */
  look: Part | undefined;
  open: (view: View) => void;
}): ComponentChildren {
  const { control, view, look, open } = props;
  const { state } = control;
  const box = useRef<HTMLDivElement>(null);
  /** An address such as #alarm starts at its part, without sliding there. */
  const shown = useRef(false);

  useEffect(() => {
    for (const [name, text] of Object.entries(liveTexts(state))) {
      for (const element of box.current?.querySelectorAll(`[data-live="${name}"]`) ?? []) {
        element.textContent = text;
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

  const target = look ?? (view === "overview" ? undefined : view);
  useEffect(() => {
    const strip = box.current;
    if (!strip) return;
    const part = target && strip.querySelector(`[data-open="${target}"]`);
    const place = part?.getBoundingClientRect();
    const left = place
      ? strip.scrollLeft +
        place.left -
        strip.getBoundingClientRect().left +
        place.width / 2 -
        strip.clientWidth / 2
      : 0;
    const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
    strip.scrollTo({ left, behavior: still || !shown.current ? "auto" : "smooth" });
    shown.current = true;
  }, [target, view]);

  return (
    <div className="stage drawing">
      <div
        ref={box}
        className="strip"
        data-alarm={alarmState(state.signals)}
        data-lid={state.lidOpen ? "open" : "closed"}
        data-power={state.powered ? "on" : "off"}
        data-reach={state.outOfReach || !state.powered ? "no" : "yes"}
        data-probe={state.unplugged ? "unplugged" : "in"}
        dangerouslySetInnerHTML={drawing}
      />
      <Status control={control} />
    </div>
  );
}
