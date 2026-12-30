function createOllamaHealthCheck({ fetchImpl = fetch, endpoint = "http://127.0.0.1:11434/api/tags", timeoutMs = 5000 } = {}) {
  return async function check() {
    let response;
    try {
      response = await fetchImpl(endpoint, { method: "GET", signal: AbortSignal.timeout(timeoutMs) });
    } catch {
      return { ok: false, message: "Ollama não respondeu em 127.0.0.1:11434. Abra o Ollama e tente novamente." };
    }
    if (!response || !response.ok) {
      return { ok: false, message: `Ollama respondeu com HTTP ${response?.status || "desconhecido"}. Verifique o serviço local.` };
    }
    let data;
    try { data = await response.json(); } catch {
      return { ok: false, message: "Ollama retornou uma resposta inválida." };
    }
    const models = Array.isArray(data?.models) ? data.models : [];
    const available = models.some(item => typeof item?.name === "string" && (item.name === "llama3.1:8b" || item.name.startsWith("llama3.1:8b-")));
    if (!available) {
      const names = models.map(item => item?.name).filter(name => typeof name === "string");
      return { ok: false, message: names.length
        ? `Ollama está ativo, mas llama3.1:8b não está instalado. Modelos encontrados: ${names.slice(0, 4).join(", ")}.`
        : "Ollama está ativo, mas não há modelos instalados. Instale llama3.1:8b para usar o provedor local." };
    }
    return { ok: true, message: "Ollama está ativo e llama3.1:8b está instalado." };
  };
}

module.exports = { createOllamaHealthCheck };
