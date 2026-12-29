import type { ComponentChildren } from "preact";

type Kind = "real" | "stand-in" | "planned";

const kindText: Record<Kind, string> = {
  real: "Project code, runs here",
  "stand-in": "Simulated",
  planned: "Not built yet",
};

/** In the order that the data flows. Change a kind when its milestone is done. */
const parts: { name: string; text: string; kind: Kind }[] = [
  {
    name: "Cool box",
    text: "A heat model with walls, a lid, ice packs and a load",
    kind: "stand-in",
  },
  { name: "Two probes", text: "Answer like the real sensors, and can fail", kind: "stand-in" },
  { name: "Probe driver", text: "Checks every answer before using it", kind: "real" },
  {
    name: "Record log",
    text: "Keeps stored readings safe when the power fails",
    kind: "real",
  },
  { name: "Lid switch", text: "Notes in each record whether the lid was open", kind: "real" },
  { name: "Battery warning", text: "Warns when the cells are nearly empty", kind: "real" },
  { name: "Memory chip", text: "Follows the rules of real flash memory", kind: "stand-in" },
  {
    name: "Calibration",
    text: "Calibrates the load probe with three reference points",
    kind: "real",
  },
  { name: "Radio link", text: "Sends readings, and catches up after an outage", kind: "real" },
  {
    name: "Encryption",
    text: "Hides the radio messages, and refuses old or changed ones",
    kind: "real",
  },
  { name: "Radio", text: "Takes as long as a real one, and can lose reach", kind: "stand-in" },
  { name: "Gateway", text: "Checks that every reading arrives unchanged", kind: "real" },
  { name: "Alarm", text: "Warns at a limit, or when a probe fails", kind: "real" },
  { name: "Signed report", text: "Shows whether a reading was changed", kind: "real" },
  { name: "Dashboard", text: "Shows trips on the computer of the gateway", kind: "real" },
  {
    name: "Practice trips",
    text: "1,000 trips with other loads, packs and lid openings",
    kind: "stand-in",
  },
  { name: "Forecast", text: "A small AI model that sees a limit coming", kind: "real" },
  {
    name: "Chip emulator",
    text: "Runs the complete firmware on a simulated ESP32-S3, in the tests on GitHub",
    kind: "stand-in",
  },
  {
    name: "Real hardware",
    text: "Nothing has run on a real board yet. The logger page has a drawing of the parts",
    kind: "planned",
  },
];

export function Parts(): ComponentChildren {
  return (
    <section className="panel parts" aria-labelledby="parts-title">
      <h2 id="parts-title">What is built so far</h2>
      <ul>
        {parts.map(({ name, text, kind }) => (
          <li key={name} className={`part-block ${kind}`}>
            <strong>{name}</strong>
            <span>{text}</span>
            <span className="kind">{kindText[kind]}</span>
          </li>
        ))}
      </ul>
    </section>
  );
}
