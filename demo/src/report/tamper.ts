const RECORD_SIZE = 64;
/** Where a record keeps the temperature of the contents. See docs/record-log.md. */
const TEMPERATURE = 20;

const toBytes = (text: string): Uint8Array =>
  Uint8Array.from(atob(text.replaceAll("-", "+").replaceAll("_", "/")), (c) => c.charCodeAt(0));

function toText(bytes: Uint8Array): string {
  let text = "";
  for (const byte of bytes) text += String.fromCharCode(byte);
  return btoa(text).replaceAll("+", "-").replaceAll("/", "_").replaceAll("=", "");
}

export interface Tampered {
  text: string;
  /** Hundredths of a degree Celsius. */
  before: number;
  after: number;
}

/** Makes the warmest reading two degrees colder, as someone might who wants to hide it. */
export function tamper(report: string): Tampered {
  const envelope = JSON.parse(report) as Record<string, string>;
  const contents = JSON.parse(
    new TextDecoder().decode(toBytes(envelope["payload"] ?? "")),
  ) as Record<string, unknown>;
  const records = toBytes(String(contents["records"]));
  const view = new DataView(records.buffer);
  let warmest = TEMPERATURE;
  for (let at = TEMPERATURE; at < records.length; at += RECORD_SIZE) {
    if (view.getInt16(at, true) > view.getInt16(warmest, true)) warmest = at;
  }
  const before = view.getInt16(warmest, true);
  const after = before - 200;
  view.setInt16(warmest, after, true);
  const payload = new TextEncoder().encode(
    JSON.stringify({ ...contents, records: toText(records) }),
  );
  return {
    text: JSON.stringify({ ...envelope, payload: toText(payload) }),
    before,
    after,
  };
}
