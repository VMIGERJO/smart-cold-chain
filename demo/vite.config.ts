import { defineConfig } from "vitest/config";

export default defineConfig({
  server: { port: 8791 },
  // Never publish the source: no source maps.
  build: { sourcemap: false, assetsInlineLimit: 0 },
  test: { include: ["tests/**/*.test.ts"] },
});
