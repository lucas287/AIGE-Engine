const fs = require("node:fs");
const path = require("node:path");

const PROVIDERS = new Set(["openai", "gemini"]);

function createKeyStore({ safeStorage, filePath }) {
  function readEncrypted() {
    try {
      const parsed = JSON.parse(fs.readFileSync(filePath, "utf8"));
      if (parsed.version !== 1 || typeof parsed.keys !== "object" || !parsed.keys) return {};
      return parsed.keys;
    } catch (error) {
      if (error && error.code === "ENOENT") return {};
      throw new Error("Não foi possível ler o armazenamento seguro de chaves.");
    }
  }

  function readKey(provider) {
    if (!PROVIDERS.has(provider)) throw new Error("Provedor de IA inválido.");
    const encoded = readEncrypted()[provider];
    if (!encoded) return "";
    if (!safeStorage.isEncryptionAvailable()) {
      throw new Error("A proteção de credenciais do Windows está indisponível.");
    }
    try {
      return safeStorage.decryptString(Buffer.from(encoded, "base64"));
    } catch {
      throw new Error("Não foi possível desbloquear a chave salva.");
    }
  }

  function writeKeys(keys) {
    if (!safeStorage.isEncryptionAvailable()) {
      throw new Error("A proteção de credenciais do Windows está indisponível. Nenhuma chave foi salva.");
    }
    fs.mkdirSync(path.dirname(filePath), { recursive: true });
    const encrypted = {};
    for (const provider of PROVIDERS) {
      if (keys[provider]) encrypted[provider] = safeStorage.encryptString(keys[provider]).toString("base64");
    }
    const temporary = filePath + ".tmp";
    fs.writeFileSync(temporary, JSON.stringify({ version: 1, keys: encrypted }), { encoding: "utf8", mode: 0o600 });
    fs.renameSync(temporary, filePath);
  }

  return {
    status() {
      const keys = readEncrypted();
      return { openai: Boolean(keys.openai), gemini: Boolean(keys.gemini), encryptionAvailable: safeStorage.isEncryptionAvailable() };
    },
    save(provider, value) {
      if (!PROVIDERS.has(provider)) throw new Error("Provedor de IA inválido.");
      const key = typeof value === "string" ? value.trim() : "";
      if (key.length < 8 || key.length > 4096 || /[\\r\\n\\0]/.test(key)) {
        throw new Error("Informe uma chave API válida.");
      }
      const keys = { openai: readKey("openai"), gemini: readKey("gemini") };
      keys[provider] = key;
      writeKeys(keys);
      return this.status();
    },
    remove(provider) {
      if (!PROVIDERS.has(provider)) throw new Error("Provedor de IA inválido.");
      const keys = { openai: readKey("openai"), gemini: readKey("gemini") };
      keys[provider] = "";
      writeKeys(keys);
      return this.status();
    },
    readKey
  };
}

module.exports = { createKeyStore };
