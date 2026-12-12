import { defineConfig } from "@playwright/test";
import { fileURLToPath } from "node:url";

const url = "http://127.0.0.1:4179/riscsim/";

export default defineConfig({
  testDir: ".",
  outputDir: fileURLToPath(new URL("../../build/playwright-results", import.meta.url)),
  workers: 1,
  use: { baseURL: url, headless: true },
  webServer: { command: "node serve.mjs", url },
  projects: [
    { name: "chromium", use: { browserName: "chromium" } },
    { name: "firefox", use: { browserName: "firefox" } },
  ],
});
