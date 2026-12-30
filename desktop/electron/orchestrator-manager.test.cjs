const test = require("node:test");
const assert = require("node:assert/strict");
const { EventEmitter } = require("node:events");
const { createOrchestratorManager } = require("./orchestrator-manager.cjs");

function childProcess() {
  const child = new EventEmitter();
  child.killed = false;
  child.kill = () => { child.killed = true; child.emit("exit", 0); return true; };
  return child;
}

function base(overrides = {}) {
  const calls = [];
  const keys = { openai: "openai-test-secret", gemini: "gemini-test-secret" };
  const manager = createOrchestratorManager({
    spawnImpl: (...args) => {
      calls.push(args);
      return overrides.child || childProcess();
    },
    fetchImpl: overrides.fetchImpl || (async () => ({ ok: false })),
    keyStore: { readKey: (provider) => keys[provider] || "" },
    repoRoot: "/repo/AIGE",
    platform: "win32",
    env: { PATH: "safe-path" },
    startupTimeoutMs: overrides.startupTimeoutMs ?? 25,
    pollIntervalMs: 1,
    sleep: async () => {},
    ...overrides.options
  });
  return { manager, calls };
}

test("starts uvicorn with encrypted-store keys injected only into child environment", async () => {
  let requests = 0;
  const { manager, calls } = base({ fetchImpl: async () => ({ ok: ++requests > 1 }) });
  const result = await manager.start();
  assert.equal(result.running, true);
  assert.equal(result.managed, true);
  assert.equal(calls.length, 1);
  assert.equal(calls[0][0], "/repo/AIGE/orchestrator/.venv/Scripts/python.exe");
  assert.deepEqual(calls[0][1], ["-m", "uvicorn", "app.main:app", "--host", "127.0.0.1", "--port", "8765"]);
  assert.equal(calls[0][2].cwd, "/repo/AIGE/orchestrator");
  assert.equal(calls[0][2].env.OPENAI_API_KEY, "openai-test-secret");
  assert.equal(calls[0][2].env.GEMINI_API_KEY, "gemini-test-secret");
  assert.equal(calls[0][2].env.PATH, "safe-path");
});

test("does not spawn or claim ownership when another orchestrator is already healthy", async () => {
  const { manager, calls } = base({ fetchImpl: async () => ({ ok: true }) });
  const result = await manager.start();
  assert.equal(result.running, true);
  assert.equal(result.managed, false);
  assert.equal(calls.length, 0);
  assert.equal(manager.stop().running, false);
});

test("stop only kills the child process created by this manager", async () => {
  const child = childProcess();
  let requests = 0;
  const { manager } = base({ child, fetchImpl: async () => ({ ok: ++requests > 1 }) });
  assert.equal((await manager.start()).managed, true);
  const result = manager.stop();
  assert.equal(child.killed, true);
  assert.equal(result.running, false);
  assert.match(result.message, /encerrado/);
});

test("times out and cleans up its own child when health never becomes ready", async () => {
  const child = childProcess();
  const { manager } = base({ child, startupTimeoutMs: 5 });
  const result = await manager.start();
  assert.equal(result.running, false);
  assert.equal(child.killed, true);
  assert.match(result.message, /Tempo limite/);
});

test("reports early child exit without claiming the service is running", async () => {
  const child = childProcess();
  const { manager } = base({
    child,
    fetchImpl: async () => { child.emit("exit", 1); return { ok: false }; }
  });
  const result = await manager.start();
  assert.equal(result.running, false);
  assert.match(result.message, /encerrou antes/);
});

test("does not launch when saved credentials cannot be decrypted", async () => {
  const calls = [];
  const manager = createOrchestratorManager({
    spawnImpl: (...args) => { calls.push(args); return childProcess(); },
    fetchImpl: async () => ({ ok: false }),
    keyStore: { readKey: () => { throw new Error("decrypt failed"); } },
    repoRoot: "/repo/AIGE",
    platform: "win32",
    env: {},
    sleep: async () => {}
  });
  const result = await manager.start();
  assert.equal(result.running, false);
  assert.equal(calls.length, 0);
  assert.match(result.message, /desbloquear as credenciais/);
});

test("identifies a port conflict without terminating an unrelated process", async () => {
  const child = childProcess();
  child.stderr = new EventEmitter();
  let requests = 0;
  const { manager } = base({
    child,
    fetchImpl: async () => {
      if (++requests > 1) {
        child.stderr.emit("data", "ERROR: [Errno 10048] address already in use");
        child.emit("exit", 1);
      }
      return { ok: false };
    }
  });
  const result = await manager.start();
  assert.equal(result.running, false);
  assert.match(result.message, /porta 8765 já está ocupada/);
});
