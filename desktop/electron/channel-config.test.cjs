const test = require("node:test");
const assert = require("node:assert/strict");
const { resolveChannelConfig } = require("./channel-config.cjs");

test("stable AIGE keeps its existing identity, user data folder and Orchestrator port", () => {
  assert.deepEqual(resolveChannelConfig("AIGE"), {
    channel: "stable",
    productName: "AIGE",
    userDataDirectory: "AIGE",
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
