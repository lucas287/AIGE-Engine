const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { createProject, readProject } = require("./project-manager.cjs");

test("creates a project using the native AIGE project format", () => {
  const parentDirectory = fs.mkdtempSync(path.join(os.tmpdir(), "aige-project-"));
  const project = createProject({ parentDirectory, name: "MeuJogo" });
  assert.equal(project.name, "MeuJogo");
  assert.equal(fs.existsSync(path.join(project.root, "Assets")), true);
  assert.equal(fs.existsSync(path.join(project.root, "Scenes")), true);
  assert.equal(fs.existsSync(path.join(project.root, "Scripts")), true);
  assert.match(fs.readFileSync(project.configPath, "utf8"), /^AIGE_PROJECT 1/);
  assert.equal(readProject(project.configPath).root, project.root);
  fs.rmSync(parentDirectory, { recursive: true, force: true });
});

test("rejects malformed, incomplete and path-traversing projects", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "aige-project-invalid-"));
  fs.mkdirSync(path.join(root, "Assets"));
  fs.mkdirSync(path.join(root, "Scenes"));
  fs.mkdirSync(path.join(root, "Scripts"));
  const config = path.join(root, "project.aige");
  fs.writeFileSync(config, 'AIGE_PROJECT 1\nname "Bad"\ndefault_scene "../outside.aige"\n');
  assert.throws(() => readProject(config), /configurações inválidas/);
  fs.writeFileSync(config, 'AIGE_PROJECT 1\nname "Bad"\ndefault_scene "Scenes/Main.aige"\n');
  fs.rmSync(path.join(root, "Scripts"), { recursive: true });
  assert.throws(() => readProject(config), /pasta Scripts/);
  fs.rmSync(root, { recursive: true, force: true });
});

test("does not overwrite an existing project", () => {
  const parentDirectory = fs.mkdtempSync(path.join(os.tmpdir(), "aige-project-existing-"));
  createProject({ parentDirectory, name: "Existing" });
  assert.throws(() => createProject({ parentDirectory, name: "Existing" }), /Já existe/);
  fs.rmSync(parentDirectory, { recursive: true, force: true });
});
