import { hashes, keygen, sign, verify } from "@noble/ed25519";
import { sha512 } from "@noble/hashes/sha2.js";
import { loadPyodide } from "pyodide";
// The gateway's own files. They are part of the page, and Python runs them unchanged.
import init from "../../../gateway/cold_chain_gateway/__init__.py?raw";
import records from "../../../gateway/cold_chain_gateway/records.py?raw";
import report from "../../../gateway/cold_chain_gateway/report.py?raw";
import summary from "../../../gateway/cold_chain_gateway/summary.py?raw";
import type { TripBytes } from "../sim/types.ts";
import type { CheckResult } from "../views/trip-data.ts";
import glue from "./glue.py?raw";

const sources = { __init__: init, records, report, summary, glue };
const FOLDER = "/home/pyodide/cold_chain_gateway";

/** The gateway's Python code, with a new signing key. */
export interface Office {
  makeReport: (bytes: TripBytes, madeAt: number) => string;
  checkReport: (text: string) => CheckResult;
}

/** The part of Python's own file system that is used here. */
interface Files {
  mkdirTree: (folder: string) => void;
  writeFile: (path: string, text: string) => void;
}

interface Glue {
  make: (
    bytes: TripBytes,
    madeAt: number,
    publicKey: Uint8Array,
    sign: (data: Uint8Array) => Uint8Array,
  ) => string;
  check: (
    text: string,
    publicKey: Uint8Array,
    verify: (key: Uint8Array, signature: Uint8Array, data: Uint8Array) => boolean,
  ) => string;
}

/** Starts Python. Without `indexURL` it finds its files itself, which works outside a browser. */
export async function openOffice(indexURL?: string): Promise<Office> {
  hashes.sha512 = sha512;
  const python = await loadPyodide(indexURL ? { indexURL } : {});
  const files = python.FS as Files;
  files.mkdirTree(FOLDER);
  for (const [name, source] of Object.entries(sources)) {
    files.writeFile(`${FOLDER}/${name}.py`, source);
  }
  python.runPython(`import sys; sys.path.insert(0, "/home/pyodide")`);
  const { make, check } = python.pyimport("cold_chain_gateway.glue") as Glue;
  // Made for this visit, and gone when the page closes.
  const { secretKey, publicKey } = keygen();
  return {
    makeReport: (bytes, madeAt) =>
      make(bytes, madeAt, publicKey, (data) => sign(data, secretKey)),
    checkReport: (text) =>
      JSON.parse(
        check(text, publicKey, (key, signature, data) => {
          // A signature of the wrong length throws here.
          try {
            return verify(signature, data, key);
          } catch {
            return false;
          }
        }),
      ) as CheckResult,
  };
}
