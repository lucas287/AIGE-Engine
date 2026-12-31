const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const { resolveChannelConfig } = require("./channel-config.cjs");

test("stable AIGE keeps its existing identity, user data folder and Orchestrator port", () => {
  assert.deepEqual(resolveChannelConfig("AIGE"), {
    channel: "stable",
    productName: "AIGE",
    userDataDirectory: null,
    orchestratorPort: 8765,
    orchestratorBaseUrl: "http://127.0.0.1:8765"
  });
});

test("AIGE Beta uses isolated user data and a separate Orchestrator port", () => {
  assert.deepEqual(resolveChannelConfig("AIGE Beta"), {
    channel: "beta",
    productName: "AIGE Beta",
    userDataDirectory: "AIGE Beta",
    orchestratorPort: 8766,
    orchestratorBaseUrl: "http://127.0.0.1:8766"
  });
});

test("explicit beta channel works when the app name is not available yet", () => {
  assert.equal(resolveChannelConfig("aige-desktop", "beta").orchestratorPort, 8766);
  assert.equal(resolveChannelConfig("aige-desktop", "beta").userDataDirectory, "AIGE Beta");
});

test("unknown channel values safely resolve to stable", () => {
  assert.equal(resolveChannelConfig("AIGE", "preview").channel, "stable");
});

test("packaged Vite assets use relative paths so Electron loadFile can render the Launcher", () => {
  const viteConfig = fs.readFileSync(path.join(__dirname, "..", "vite.config.ts"), "utf8");
  assert.match(viteConfig, /base:\s*["']\.\/["']/);
});

test("Electron removes its default English menu from the Portuguese Launcher", () => {
  const mainSource = fs.readFileSync(path.join(__dirname, "main.cjs"), "utf8");
  assert.match(mainSource, /Menu\.setApplicationMenu\(null\)/);
  assert.match(mainSource, /autoHideMenuBar:\s*true/);
});

test("BrowserWindow does not point at a missing icon inside dist/assets", () => {
  const mainSource = fs.readFileSync(path.join(__dirname, "main.cjs"), "utf8");
  assert.doesNotMatch(mainSource, /dist["'],\s*["']assets["'],\s*["']aige-icon\.ico/);
});
