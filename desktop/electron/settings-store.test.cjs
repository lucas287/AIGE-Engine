const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { createSettingsStore } = require("./settings-store.cjs");

test("uses Ollama as the safe default when no preferences exist", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "aige-settings-"));
  try {
    const store = createSettingsStore({ filePath: path.join(root, "settings.json") });
    assert.deepEqual(store.read(), { defaultProvider: "ollama" });
  } finally { fs.rmSync(root, { recursive: true, force: true }); }
});

test("persists and reloads each supported default provider", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "aige-settings-"));
  try {
    const filePath = path.join(root, "settings.json");
    const store = createSettingsStore({ filePath });
    for (const provider of ["ollama", "gemini", "openai"]) {
      assert.deepEqual(store.saveDefaultProvider(provider), { defaultProvider: provider });
      assert.deepEqual(createSettingsStore({ filePath }).read(), { defaultProvider: provider });
    }
    const saved = JSON.parse(fs.readFileSync(filePath, "utf8"));
    assert.equal(saved.version, 1);
    assert.equal(saved.defaultProvider, "openai");
  } finally { fs.rmSync(root, { recursive: true, force: true }); }
});

test("rejects unsupported providers without writing preferences", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "aige-settings-"));
  try {
    const store = createSettingsStore({ filePath: path.join(root, "settings.json") });
    assert.throws(() => store.saveDefaultProvider("mock"), /Provedor padrão inválido/);
    assert.equal(fs.existsSync(path.join(root, "settings.json")), false);
  } finally { fs.rmSync(root, { recursive: true, force: true }); }
});

test("falls back to Ollama when the preference file contains an unsupported version or provider", () => {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "aige-settings-"));
  try {
    const filePath = path.join(root, "settings.json");
    fs.writeFileSync(filePath, JSON.stringify({ version: 99, defaultProvider: "openai" }));
    assert.deepEqual(createSettingsStore({ filePath }).read(), { defaultProvider: "ollama" });
    fs.writeFileSync(filePath, JSON.stringify({ version: 1, defaultProvider: "unknown" }));
    assert.deepEqual(createSettingsStore({ filePath }).read(), { defaultProvider: "ollama" });
  } finally { fs.rmSync(root, { recursive: true, force: true }); }
});
