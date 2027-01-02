const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { createKeyStore } = require("./key-store.cjs");

function fixture() {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "aige-key-store-"));
  const safeStorage = {
    isEncryptionAvailable: () => true,
    encryptString: (value) => Buffer.from("encrypted:" + value),
    decryptString: (value) => {
      const decoded = value.toString();
      if (!decoded.startsWith("encrypted:")) throw new Error("bad ciphertext");
      return decoded.slice("encrypted:".length);
    }
  };
  return { store: createKeyStore({ safeStorage, filePath: path.join(directory, "secrets.json") }), directory };
}

test("stores API keys encrypted and exposes only presence status", () => {
  const { store, directory } = fixture();
  const status = store.save("openai", "sk-test-12345678");
  assert.equal(status.openai, true);
  assert.equal(status.gemini, false);
  assert.equal(store.readKey("openai"), "sk-test-12345678");
  const disk = fs.readFileSync(path.join(directory, "secrets.json"), "utf8");
  assert.equal(disk.includes("sk-test-12345678"), false);
  const persisted = JSON.parse(disk);
  assert.equal(persisted.version, 1);
  assert.equal(persisted.keys.openai, Buffer.from("encrypted:sk-test-12345678").toString("base64"));
  assert.notEqual(persisted.keys.openai, "sk-test-12345678");
  fs.rmSync(directory, { recursive: true, force: true });
});

test("removes a saved key without affecting the other provider", () => {
  const { store, directory } = fixture();
  store.save("openai", "sk-test-12345678");
  store.save("gemini", "AIza-test-12345678");
  const status = store.remove("openai");
  assert.equal(status.openai, false);
  assert.equal(status.gemini, true);
  assert.equal(store.readKey("gemini"), "AIza-test-12345678");
  fs.rmSync(directory, { recursive: true, force: true });
});

test("refuses to save when OS encryption is unavailable", () => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "aige-key-store-"));
  const safeStorage = { isEncryptionAvailable: () => false };
  const store = createKeyStore({ safeStorage, filePath: path.join(directory, "secrets.json") });
  assert.throws(() => store.save("openai", "sk-test-12345678"), /proteção de credenciais/);
  assert.equal(fs.existsSync(path.join(directory, "secrets.json")), false);
  fs.rmSync(directory, { recursive: true, force: true });
});

test("rejects unknown providers and malformed keys", () => {
  const { store, directory } = fixture();
  assert.throws(() => store.save("ollama", "not-a-key"), /inválido/);
  assert.throws(() => store.save("openai", "short"), /chave API válida/);
  assert.doesNotThrow(() => store.save("openai", "sk-green-0123456789"));
  assert.throws(() => store.save("openai", "sk-valid-12\n345678"), /chave API válida/);
  assert.throws(() => store.save("openai", "sk-valid-12\r345678"), /chave API válida/);
  assert.throws(() => store.save("openai", "sk-valid-12" + "\0" + "345678"), /chave API válida/);
  fs.rmSync(directory, { recursive: true, force: true });
});
