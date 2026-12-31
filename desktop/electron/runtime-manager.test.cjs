const test = require("node:test");
const assert = require("node:assert/strict");
const { EventEmitter } = require("node:events");
const { createRuntimeManager } = require("./runtime-manager.cjs");

function childProcess() {
  const child = new EventEmitter();
  child.killed = false;
  child.kill = () => { child.killed = true; child.emit("exit", 0); return true; };
  return child;
}

test("launches the existing Windows native editor executable", () => {
  const calls = [];
  const child = childProcess();
  const manager = createRuntimeManager({
    spawnImpl: (...args) => { calls.push(args); return child; },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    existsSync: (file) => file === require("node:path").win32.join("C:\\repo\\AIGE", "engine", "build", "Release", "aige_runtime.exe"),
    statSync: () => ({ isFile: () => true }),
    env: { PATH: "safe-path" }
  });
  const result = manager.start();
  assert.equal(result.running, true);
  assert.equal(result.managed, true);
  assert.equal(calls[0][0], require("node:path").win32.join("C:\\repo\\AIGE", "engine", "build", "Release", "aige_runtime.exe"));
  assert.deepEqual(calls[0][1], []);
  assert.equal(calls[0][2].cwd, "C:\\repo\\AIGE");
  assert.equal(calls[0][2].env.PATH, "safe-path");
  assert.equal(manager.stop().running, false);
  assert.equal(child.killed, true);
});

test("does not launch when the native executable is missing", () => {
  let spawned = false;
  const manager = createRuntimeManager({
    spawnImpl: () => { spawned = true; return childProcess(); },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    existsSync: () => false
  });
  const result = manager.start();
  assert.equal(result.running, false);
  assert.equal(spawned, false);
  assert.match(result.message, /Editor nativo não encontrado/);
});

test("does not create a second editor process when already running", () => {
  let count = 0;
  const manager = createRuntimeManager({
    spawnImpl: () => { count += 1; return childProcess(); },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    existsSync: () => true
  });
  manager.start();
  assert.equal(manager.start().alreadyRunning, true);
  assert.equal(count, 1);
});

test("opens the selected project by passing its project.aige path to the native editor", () => {
  const calls = [];
  const manager = createRuntimeManager({
    spawnImpl: (...args) => { calls.push(args); return childProcess(); },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    existsSync: (file) => file === require("node:path").win32.join("C:\\repo\\AIGE", "engine", "build", "Release", "aige_runtime.exe"),
    statSync: (file) => {
      assert.equal(file, "C:\\games\\MyGame\\project.aige");
      return { isFile: () => true };
    }
  });
  const result = manager.start("C:\\games\\MyGame\\project.aige");
  assert.equal(result.running, true);
  assert.deepEqual(calls[0][1], ["--project", "C:\\games\\MyGame\\project.aige"]);
  assert.match(result.message, /projeto selecionado/);
});

test("does not launch the editor with a missing or unsafe project path", () => {
  let spawned = false;
  const manager = createRuntimeManager({
    spawnImpl: () => { spawned = true; return childProcess(); },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    existsSync: () => true,
    statSync: () => { throw new Error("not found"); }
  });
  const result = manager.start("C:\\games\\Missing\\project.aige");
  assert.equal(result.running, false);
  assert.equal(spawned, false);
  assert.match(result.message, /Projeto inválido/);
});

test("passes a validated pending AI task to the native editor with its project", () => {
  const calls = [];
  const manager = createRuntimeManager({
    spawnImpl: (...args) => { calls.push(args); return childProcess(); },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    existsSync: (file) => file === require("node:path").win32.join("C:\\repo\\AIGE", "engine", "build", "Release", "aige_runtime.exe"),
    statSync: () => ({ isFile: () => true })
  });
  const result = manager.start("C:\\games\\MyGame\\project.aige", "task-0123456789abcdef0123456789abcdef");
  assert.equal(result.running, true);
  assert.deepEqual(calls[0][1], ["--project", "C:\\games\\MyGame\\project.aige", "--task", "task-0123456789abcdef0123456789abcdef"]);
});

test("rejects a malformed task identifier before starting the native editor", () => {
  let spawned = false;
  const manager = createRuntimeManager({
    spawnImpl: () => { spawned = true; return childProcess(); },
    repoRoot: "C:\\repo\\AIGE",
    platform: "win32",
    existsSync: () => true,
    statSync: () => ({ isFile: () => true })
  });
  const result = manager.start("C:\\games\\MyGame\\project.aige", "task-invalid");
  assert.equal(result.running, false);
  assert.equal(spawned, false);
  assert.match(result.message, /Identificador da tarefa inválido/);
});

test("uses the bundled native editor and its resource directory when configured", () => {
  const calls = [];
  const manager = createRuntimeManager({
    spawnImpl: (...args) => { calls.push(args); return childProcess(); },
    repoRoot: "C:\\opt\\AIGE\\resources",
    platform: "win32",
    executablePath: require("node:path").win32.join("C:\\opt\\AIGE\\resources", "runtime", "aige_runtime.exe"),
    workingDirectory: "C:\\opt\\AIGE\\resources\\runtime",
    existsSync: () => true
  });
  const result = manager.start();
  assert.equal(result.running, true);
  assert.equal(calls[0][0], require("node:path").win32.join("C:\\opt\\AIGE\\resources", "runtime", "aige_runtime.exe"));
  assert.equal(calls[0][2].cwd, "C:\\opt\\AIGE\\resources\\runtime");
});
