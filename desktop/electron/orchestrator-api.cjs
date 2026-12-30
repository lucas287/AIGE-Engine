const BASE_URL = "http://127.0.0.1:8765";
const ALLOWED_ROUTE = /^\/api\/tasks(?:\/task-[a-f0-9]{32}\/(?:generate-plan|approve))?$/;

function createOrchestratorApi({ fetchImpl = fetch, baseUrl = BASE_URL, timeoutMs = 300000 } = {}) {
  const origin = new URL(baseUrl).origin;

  async function request(route, body = {}) {
    if (typeof route !== "string") return { ok: false, status: 400, data: { detail: "Rota inválida." } };
    let target;
    try { target = new URL(route, baseUrl); } catch {
      return { ok: false, status: 400, data: { detail: "Rota inválida." } };
    }
    if (target.origin !== origin || target.search || target.hash || !ALLOWED_ROUTE.test(target.pathname)) {
      return { ok: false, status: 403, data: { detail: "Operação não permitida pelo Launcher." } };
    }
    if (!body || typeof body !== "object" || Array.isArray(body)) {
      return { ok: false, status: 400, data: { detail: "Corpo da solicitação inválido." } };
    }
    const serialized = JSON.stringify(body);
    if (Buffer.byteLength(serialized, "utf8") > 65536) {
      return { ok: false, status: 413, data: { detail: "Solicitação excede o limite permitido." } };
    }
    try {
      const response = await fetchImpl(target.toString(), {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: serialized,
        signal: AbortSignal.timeout(timeoutMs)
      });
      const data = await response.json().catch(() => ({ detail: "O Orchestrator retornou uma resposta inválida." }));
      return { ok: Boolean(response.ok), status: response.status, data };
    } catch (error) {
      const timedOut = error && (error.name === "TimeoutError" || error.name === "AbortError");
      return {
        ok: false,
        status: 0,
        data: { detail: timedOut ? "A geração excedeu o tempo limite. Verifique o provedor e tente novamente." : "Não foi possível conectar ao Orchestrator local." }
      };
    }
  }

  return { request };
}

module.exports = { createOrchestratorApi };
