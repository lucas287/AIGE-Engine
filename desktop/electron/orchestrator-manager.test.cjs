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
    repoRoot: "C:\\repo\\AIGE",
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
  assert.equal(calls[0][0], require("node:path").win32.join("C:\\repo\\AIGE", "orchestrator", ".venv", "Scripts", "python.exe"));
  assert.deepEqual(calls[0][1], ["-m", "uvicorn", "app.main:app", "--host", "127.0.0.1", "--port", "8765"]);
  assert.equal(calls[0][2].cwd, require("node:path").win32.join("C:\\repo\\AIGE", "orchestrator"));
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
    repoRoot: "C:\\repo\\AIGE",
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

test("sets the selected projects parent as the Orchestrator workspace", async () => {
  let requests = 0;
  const { manager, calls } = base({
    fetchImpl: async () => ({ ok: ++requests > 1 }),
    options: { statSync: () => ({ isDirectory: () => true }) }
  });
  const result = await manager.start("C:\\games");
  assert.equal(result.running, true);
  assert.equal(result.workspaceRoot, "C:\\games");
  assert.equal(calls[0][2].env.AIGE_WORKSPACE, "C:\\games");
});

test("restarts only its managed Orchestrator when the selected workspace changes", async () => {
  let requests = 0;
  const children = [];
  const manager = createOrchestratorManager({
    spawnImpl: (...args) => {
      const child = childProcess();
      children.push({ child, args });
      return child;
    },
    fetchImpl: async () => ({ ok: ++requests % 2 === 0 }),
    keyStore: { readKey: () => "" },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    env: {},
    statSync: () => ({ isDirectory: () => true }),
    startupTimeoutMs: 25,
    pollIntervalMs: 1,
    sleep: async () => {}
  });
  assert.equal((await manager.start("C:\\games\\one")).running, true);
  assert.equal((await manager.start("C:\\games\\two")).running, true);
  assert.equal(children.length, 2);
  assert.equal(children[0].child.killed, true);
  assert.equal(children[1].args[2].env.AIGE_WORKSPACE, "C:\\games\\two");
});

test("rejects an invalid workspace before spawning Orchestrator", async () => {
  let spawned = false;
  const manager = createOrchestratorManager({
    spawnImpl: () => { spawned = true; return childProcess(); },
    fetchImpl: async () => ({ ok: false }),
    keyStore: { readKey: () => "" },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    env: {},
    statSync: () => { throw new Error("not a directory"); }
  });
  const result = await manager.start("/missing/projects");
  assert.equal(result.running, false);
  assert.equal(spawned, false);
  assert.match(result.message, /Pasta de projetos inválida/);
});

test("waits for the managed Orchestrator to exit before spawning with a new workspace", async () => {
  let requests = 0;
  const first = childProcess();
  const spawnOrder = [];
  let firstExited = false;
  first.once("exit", () => { firstExited = true; });
  first.kill = () => { first.killed = true; return true; };
  const manager = createOrchestratorManager({
    spawnImpl: (...args) => {
      spawnOrder.push(args[2].env.AIGE_WORKSPACE);
      return spawnOrder.length === 1 ? first : childProcess();
    },
    fetchImpl: async () => ({ ok: ++requests % 2 === 0 }),
    keyStore: { readKey: () => "" },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    env: {},
    statSync: () => ({ isDirectory: () => true }),
    startupTimeoutMs: 25,
    pollIntervalMs: 1,
    sleep: async () => { if (first.killed && !first.exited) first.emit("exit", 0); }
  });
  assert.equal((await manager.start("C:\\games\\one")).running, true);
  assert.equal((await manager.start("C:\\games\\two")).running, true);
  assert.deepEqual(spawnOrder, ["C:\\games\\one", "C:\\games\\two"]);
  assert.equal(firstExited, true);
});

test("uses the bundled Python and Orchestrator directory when configured", async () => {
  const calls = [];
  const child = childProcess();
  let healthChecks = 0;
  const manager = createOrchestratorManager({
    spawnImpl: (...args) => { calls.push(args); return child; },
    keyStore: { readKey: () => null },
    repoRoot: "C:\\opt\\AIGE\\resources",
    orchestratorDir: "C:\\opt\\AIGE\\resources\\orchestrator",
    pythonPath: "C:\\opt\\AIGE\\resources\\python\\python.exe",
    platform: "win32",
    fetchImpl: async () => ({ ok: ++healthChecks > 1 }),
    env: {},
    statSync: () => ({ isDirectory: () => true }),
    startupTimeoutMs: 100
  });
  const result = await manager.start("C:\\games");
  assert.equal(result.running, true);
  assert.equal(calls[0][0], "C:\\opt\\AIGE\\resources\\python\\python.exe");
  assert.equal(calls[0][2].cwd, "C:\\opt\\AIGE\\resources\\orchestrator");
  manager.stop();
});

test("uses a separate configurable port for the Beta Orchestrator", async () => {
  const calls = [];
  let checks = 0;
  const child = childProcess();
  const manager = createOrchestratorManager({
    spawnImpl: (...args) => { calls.push(args); return child; },
    fetchImpl: async (url) => {
      assert.equal(url, "http://127.0.0.1:8766/health");
      return { ok: ++checks > 1 };
    },
    keyStore: { readKey: () => "" },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    env: {},
    port: 8766,
    startupTimeoutMs: 100,
    sleep: async () => {}
  });
  const result = await manager.start();
  assert.equal(result.running, true);
  assert.equal(calls[0][1].at(-1), "8766");
  manager.stop();
});
