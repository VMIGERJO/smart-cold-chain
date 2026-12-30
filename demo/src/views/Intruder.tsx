import type { ComponentChildren } from "preact";
import type { Snapshot } from "../sim/station.ts";
import type { StationControl } from "./use-station.ts";

/** What travels in the open: the kind of message and its number. */
const OPEN_BYTES = 9;

const hex = (bytes: Uint8Array): string =>
  Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join(" ");

function result({ intrusion }: Snapshot): string {
  if (!intrusion) return "Nobody has tried anything yet.";
  if (intrusion.result === "accepted") {
    return "The gateway accepted it. That is a bug in the code.";
  }
  if (intrusion.result === "late") {
    return "Accepted, because the radio was blocked and the logger's own message never arrived. This copy is the first one the gateway hears, and nothing in it has changed. If the same message comes again, the gateway refuses it.";
  }
  return intrusion.kind === "repeated"
    ? "Refused. The gateway has already seen a message with this number, so it doesn't answer."
    : "Refused. The last 16 bytes no longer fit the message, and only the key can make new ones.";
}

/** Someone with a radio of their own, near the gateway. */
export function Intruder({ control }: { control: StationControl }): ComponentChildren {
  const { state, act } = control;
  const { lastSent } = state;
  return (
    <section className="panel intruder" aria-labelledby="intruder-title">
      <h2 id="intruder-title">What a stranger can do</h2>
      <p>
        Anyone nearby can pick up the logger's radio messages, but only its own gateway can read
        them. This is what a stranger sees of the last one. Only the underlined part is
        unencrypted: it's the kind of message and its number. The rest is encrypted with
        AES-256-GCM.
      </p>
      {lastSent ? (
        <p className="bytes">
          <mark>{hex(lastSent.subarray(0, OPEN_BYTES))}</mark>{" "}
          {hex(lastSent.subarray(OPEN_BYTES))}
        </p>
      ) : (
        <p className="muted">The logger has not sent anything yet.</p>
      )}
      <div className="row">
        <button
          type="button"
          className="quiet"
          disabled={!lastSent}
          onClick={() => act((station) => station.intrude("repeated"))}
        >
          Send it again
        </button>
        <button
          type="button"
          className="quiet"
          disabled={!lastSent}
          onClick={() => act((station) => station.intrude("changed"))}
        >
          Change it and send it
        </button>
      </div>
      <output>{result(state)}</output>
    </section>
  );
}
