import { uiKit } from "@vmigerjo/ui-kit/vite";
import { defineConfig } from "vitest/config";

export default defineConfig({
  plugins: [uiKit()],
  server: { port: 8791 },
  // Never publish the source: no source maps.
  build: { sourcemap: false, assetsInlineLimit: 0 },
  test: { include: ["tests/**/*.test.ts"] },
});
