import { uiKit } from "@vmigerjo/ui-kit/vite";
import { defineConfig } from "vitest/config";
import { pyodideFiles } from "./pyodide-files.ts";

export default defineConfig({
  plugins: [uiKit(), pyodideFiles()],
  // The gateway's Python files are in the folder above.
  server: { port: 8791, fs: { allow: [".."] } },
  worker: { format: "es" },
  // Never publish the source: no source maps.
  build: { sourcemap: false, assetsInlineLimit: 0 },
  // GitHub is sometimes three times slower than a laptop.
  test: { include: ["tests/**/*.test.ts"], testTimeout: 20_000 },
});
