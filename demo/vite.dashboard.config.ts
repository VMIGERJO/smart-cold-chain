// The dashboard of the gateway. The gateway's Python program serves it; it is not published.
import { fileURLToPath } from "node:url";
import { uiKit } from "@vmigerjo/ui-kit/vite";
import { defineConfig } from "vite";

export default defineConfig({
  root: fileURLToPath(new URL("dashboard", import.meta.url)),
  plugins: [uiKit()],
  server: { port: 8792, proxy: { "/api": "http://localhost:8790" } },
  build: { outDir: "../dist-dashboard", emptyOutDir: true, sourcemap: false },
});
