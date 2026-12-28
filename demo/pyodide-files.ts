import { readFileSync } from "node:fs";
import type { Plugin } from "vite";
import pyodide from "pyodide/package.json" with { type: "json" };

const types = {
  "pyodide.asm.mjs": "text/javascript",
  "pyodide.asm.wasm": "application/wasm",
  "python_stdlib.zip": "application/zip",
  "pyodide-lock.json": "application/json",
};
/** The version is in the path, so browsers can keep the files for good. */
const folder = `assets/pyodide-${pyodide.version}`;

const read = (name: string): Buffer =>
  readFileSync(new URL(`node_modules/pyodide/${name}`, import.meta.url));

/** Serves Python from the site itself. Nothing downloads it until someone asks for a report. */
export function pyodideFiles(): Plugin {
  return {
    name: "pyodide-files",
    config: () => ({ define: { PYODIDE_URL: JSON.stringify(`/${folder}/`) } }),
    configureServer(server) {
      for (const [name, type] of Object.entries(types)) {
        server.middlewares.use(`/${folder}/${name}`, (_request, response) => {
          response.setHeader("content-type", type);
          response.end(read(name));
        });
      }
    },
    generateBundle() {
      for (const name of Object.keys(types)) {
        this.emitFile({ type: "asset", fileName: `${folder}/${name}`, source: read(name) });
      }
    },
  };
}
