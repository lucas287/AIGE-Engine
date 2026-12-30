const fs = require("node:fs");
const path = require("node:path");

const PROVIDERS = new Set(["ollama", "gemini", "openai"]);

function createSettingsStore({ filePath, fsImpl = fs }) {
  function read() {
    try {
      const parsed = JSON.parse(fsImpl.readFileSync(filePath, "utf8"));
      if (parsed.version !== 1 || !PROVIDERS.has(parsed.defaultProvider)) return { defaultProvider: "ollama" };
      return { defaultProvider: parsed.defaultProvider };
    } catch (error) {
      if (error && error.code === "ENOENT") return { defaultProvider: "ollama" };
      throw new Error("Não foi possível ler as preferências do Launcher.");
    }
  }

  function saveDefaultProvider(provider) {
    if (!PROVIDERS.has(provider)) throw new Error("Provedor padrão inválido.");
    fsImpl.mkdirSync(path.dirname(filePath), { recursive: true });
    const temporary = filePath + ".tmp";
    fsImpl.writeFileSync(temporary, JSON.stringify({ version: 1, defaultProvider: provider }, null, 2), { encoding: "utf8", mode: 0o600 });
    fsImpl.renameSync(temporary, filePath);
    return read();
  }

  return { read, saveDefaultProvider };
}

module.exports = { createSettingsStore };
