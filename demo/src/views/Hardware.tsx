import { Folded } from "@vmigerjo/ui-kit";
import type { ComponentChildren } from "preact";
import { useEffect, useRef, useState } from "preact/hooks";
import picture from "../diagram/hardware.svg?raw";
import { type HardwareName, hardware, hardwareNames, wiresOf } from "./wiring.ts";

const label = "The hardware and its wires. Select a part to read about it.";
const drawing = {
  __html: hardwareNames.reduce(
    (svg, part) =>
      svg.replace(
        `data-open="${part}"`,
        `data-open="${part}" tabindex="0" role="button" aria-label="${hardware[part].name}"`,
      ),
    picture.replace("<svg ", `<svg role="group" aria-label="${label}" `),
  ),
};

function Wires({ part }: { part: HardwareName }): ComponentChildren {
  const wires = wiresOf(part);
  if (wires.length === 0) return null;
  return (
    <dl className="wires">
      {wires.map(({ to, use }) => (
        <div key={to}>
          <dt>{to}</dt>
          <dd>{use}</dd>
        </div>
      ))}
    </dl>
  );
}

function WireTable(): ComponentChildren {
  return (
    <table className="wire-table">
      <thead>
        <tr>
          <th>Part</th>
          <th>Goes to</th>
          <th>For</th>
        </tr>
      </thead>
      <tbody>
        {hardwareNames.flatMap((part) =>
          wiresOf(part).map(({ to, use }) => (
            <tr key={`${part} ${to}`}>
              <td>{hardware[part].name}</td>
              <td>{to}</td>
              <td>{use}</td>
            </tr>
          )),
        )}
      </tbody>
    </table>
  );
}

/** The text can be out of view: below the drawing on a phone, or behind the system drawing. */
function bringIntoView(element: HTMLElement): void {
  const { top, bottom, height } = element.getBoundingClientRect();
  const margin = 16;
  const from =
    Math.max(0, document.querySelector(".stage")?.getBoundingClientRect().bottom ?? 0) + margin;
  const to = innerHeight - margin;
  let move = 0;
  if (top < from && height <= to - from) move = top - from;
  else if (bottom > to) move = Math.min(bottom - to, Math.max(0, top - from));
  const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
  if (move !== 0) scrollBy({ top: move, behavior: still ? "auto" : "smooth" });
}

/** The real parts. A click on one shows what it does and colours its wires. */
export function Hardware(): ComponentChildren {
  const [part, setPart] = useState<HardwareName>("board");
  const box = useRef<HTMLDivElement>(null);
  const text = useRef<HTMLDivElement>(null);

  useEffect(() => {
    for (const element of box.current?.querySelectorAll("[data-open]") ?? []) {
      element.setAttribute("aria-pressed", String(element.getAttribute("data-open") === part));
    }
    for (const wire of box.current?.querySelectorAll("[data-wire], [data-joint]") ?? []) {
      const owner = wire.getAttribute("data-wire") ?? wire.getAttribute("data-joint");
      wire.classList.toggle("is-on", owner === part);
    }
  }, [part]);

  // The parts come from the drawing's own file, so they get their events here.
  useEffect(() => {
    const parts = box.current;
    const choose = (event: Event): void => {
      const target = event.target instanceof Element ? event.target : undefined;
      const name = hardwareNames.find((one) => one === target?.getAttribute("data-open"));
      if (!name) return;
      event.preventDefault();
      setPart(name);
      requestAnimationFrame(() => text.current && bringIntoView(text.current));
    };
    const press = (event: KeyboardEvent): void => {
      if (event.key === "Enter" || event.key === " ") choose(event);
    };
    parts?.addEventListener("click", choose);
    parts?.addEventListener("keydown", press);
    return () => {
      parts?.removeEventListener("click", choose);
      parts?.removeEventListener("keydown", press);
    };
  }, []);

  return (
    <section id="hardware" className="panel hardware" aria-labelledby="hardware-title">
      <h2 id="hardware-title">The real parts and their wires</h2>
      <p>
        This hardware hasn't been built yet. The drawing is the plan for it, with the pins that
        the C++ code uses. Select a part to see what it does and where its wires go.
      </p>
      <div className="hardware-view">
        <div ref={box} className="drawing hardware-drawing" dangerouslySetInnerHTML={drawing} />
        <div ref={text} className="hardware-text" aria-live="polite">
          <h3>{hardware[part].name}</h3>
          <p>{hardware[part].text}</p>
          <Wires part={part} />
        </div>
      </div>
      <Folded title="All connections">
        <WireTable />
      </Folded>
    </section>
  );
}
