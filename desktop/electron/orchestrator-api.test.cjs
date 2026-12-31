const test = require("node:test");
const assert = require("node:assert/strict");
const { createOrchestratorApi } = require("./orchestrator-api.cjs");

test("forwards only approved task routes to the loopback Orchestrator", async () => {
  const calls = [];
  const api = createOrchestratorApi({
    fetchImpl: async (...args) => { calls.push(args); return { ok: true, status: 200, json: async () => ({ task_id: "task-123" }) }; }
  });
  const result = await api.request("/api/tasks", { project: "Demo", instruction: "Create a scene" });
  assert.equal(result.ok, true);
  assert.deepEqual(result.data, { task_id: "task-123" });
  assert.equal(calls.length, 1);
  assert.equal(calls[0][0], "http://127.0.0.1:8765/api/tasks");
  assert.equal(calls[0][1].method, "POST");
  assert.deepEqual(JSON.parse(calls[0][1].body), { project: "Demo", instruction: "Create a scene" });
});

test("allows the generate-plan endpoint but never exposes approval through Launcher IPC", async () => {
  const calls = [];
  const api = createOrchestratorApi({ fetchImpl: async (...args) => { calls.push(args); return { ok: true, status: 200, json: async () => ({}) }; } });
  assert.equal((await api.request("/api/tasks/task-0123456789abcdef0123456789abcdef/generate-plan", { provider: "ollama" })).ok, true);
  assert.equal((await api.request("/api/tasks/task-0123456789abcdef0123456789abcdef/approve", { confirm: true })).ok, false);
  assert.equal(calls.length, 1);
});

test("rejects non-loopback, traversal, query-string and unsupported routes without fetching", async () => {
  let calls = 0;
  const api = createOrchestratorApi({ fetchImpl: async () => { calls += 1; return { ok: true, status: 200, json: async () => ({}) }; } });
  for (const route of [
    "https://example.com/api/tasks",
    "/api/tasks/../policy",
    "/api/tasks?anything=1",
    "/api/policy",
    "/api/tasks/task-not-a-valid-id/approve"
  ]) assert.equal((await api.request(route, {})).ok, false);
  assert.equal(calls, 0);
});

test("rejects oversized or non-object request bodies", async () => {
  let calls = 0;
  const api = createOrchestratorApi({ fetchImpl: async () => { calls += 1; return { ok: true, status: 200, json: async () => ({}) }; } });
  assert.equal((await api.request("/api/tasks", [])).status, 400);
  assert.equal((await api.request("/api/tasks", { prompt: "x".repeat(70000) })).status, 413);
  assert.equal(calls, 0);
});

test("returns a safe error when the local Orchestrator cannot be reached", async () => {
  const api = createOrchestratorApi({ fetchImpl: async () => { throw new Error("network details"); } });
  const result = await api.request("/api/tasks", {});
  assert.equal(result.ok, false);
  assert.match(result.data.detail, /conectar ao Orchestrator local/);
  assert.equal(result.data.detail.includes("network details"), false);
});

test("routes Beta requests only to the Beta Orchestrator port", async () => {
  const calls = [];
  const api = createOrchestratorApi({
    baseUrl: "http://127.0.0.1:8766",
    fetchImpl: async (...args) => {
      calls.push(args);
      return { ok: true, status: 200, json: async () => ({ channel: "beta" }) };
    }
  });
  const result = await api.request("/api/tasks", { project: "BetaDemo" });
  assert.equal(result.ok, true);
  assert.equal(result.data.channel, "beta");
  assert.equal(calls[0][0], "http://127.0.0.1:8766/api/tasks");
});
