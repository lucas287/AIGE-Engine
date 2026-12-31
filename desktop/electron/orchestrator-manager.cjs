const path = require("node:path");
const fs = require("node:fs");

function createOrchestratorManager({
  spawnImpl,
  fetchImpl = fetch,
  keyStore,
  repoRoot,
  orchestratorDir: configuredOrchestratorDir,
  platform = process.platform,
  env = process.env,
  statSync = fs.statSync,
  pythonPath,
  port = 8765,
  startupTimeoutMs = 15000,
  pollIntervalMs = 300,
  sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms))
}) {
  if (typeof spawnImpl !== "function") throw new TypeError("spawnImpl is required");
  if (!keyStore || typeof keyStore.readKey !== "function") throw new TypeError("keyStore is required");

  const pathApi = platform === "win32" ? path.win32 : path;
  const root = pathApi.resolve(repoRoot);
  const orchestratorDir = configuredOrchestratorDir ? pathApi.resolve(configuredOrchestratorDir) : pathApi.join(root, "orchestrator");
  const executable = pythonPath || env.AIGE_PYTHON || pathApi.join(
    orchestratorDir, ".venv", platform === "win32" ? "Scripts" : "bin",
    platform === "win32" ? "python.exe" : "python"
  );
  const healthUrl = `http://127.0.0.1:${port}/health`;
  let child = null;
  let startPromise = null;
  let lastError = "";

  function status() {
    return {
      running: Boolean(child && !child.exited),
      managed: Boolean(child && !child.exited),
      workspaceRoot: child && !child.exited ? child.workspaceRoot : "",
      message: lastError || (child && !child.exited ? "Orchestrator iniciado pelo Launcher." : "Orchestrator parado.")
    };
  }

  async function isHealthy() {
    try {
      const response = await fetchImpl(healthUrl, { method: "GET", signal: AbortSignal.timeout(1200) });
      return Boolean(response && response.ok);
    } catch {
      return false;
    }
  }

  async function start(workspaceRoot) {
    let requestedWorkspace = "";
    if (workspaceRoot !== undefined && workspaceRoot !== null && workspaceRoot !== "") {
      try {
        if (typeof workspaceRoot !== "string" || !pathApi.isAbsolute(workspaceRoot)) throw new Error("workspace must be absolute");
        const resolved = pathApi.resolve(workspaceRoot);
        if (!statSync(resolved).isDirectory()) throw new Error("workspace must be a directory");
        requestedWorkspace = resolved;
      } catch {
        lastError = "Pasta de projetos inválida ou inacessível. Escolha uma pasta existente."; 
        return { ...status(), running: false, managed: false, message: lastError };
      }
    }
    if (child && !child.exited) {
      if (!requestedWorkspace || child.workspaceRoot === requestedWorkspace) return { ...status(), alreadyRunning: true };
      const stopped = await stopForRestart();
      if (!stopped) return { ...status(), running: true, managed: true, message: lastError };
    }
    if (startPromise) return startPromise;
    startPromise = startInternal(requestedWorkspace);
    try {
      return await startPromise;
    } finally {
      startPromise = null;
    }
  }

  async function startInternal(requestedWorkspace) {
    lastError = "";
    if (await isHealthy()) {
      lastError = requestedWorkspace
        ? `Já existe um Orchestrator externo na porta ${port}. O Launcher não consegue confirmar nem alterar a pasta de projetos desse processo; encerre-o e tente novamente.`
        : "Já existe um Orchestrator respondendo na porta configurada; o Launcher não assumiu seu processo."; 
      return { running: true, managed: false, workspaceRoot: "", workspaceConfigured: !requestedWorkspace, message: lastError };
    }

    const childEnv = { ...env };
    let openaiKey;
    let geminiKey;
    try {
      openaiKey = keyStore.readKey("openai");
      geminiKey = keyStore.readKey("gemini");
    } catch {
      lastError = "Não foi possível desbloquear as credenciais salvas. Abra Configurações e valide as chaves.";
      return { running: false, managed: false, message: lastError };
    }
    if (openaiKey) childEnv.OPENAI_API_KEY = openaiKey;
    else delete childEnv.OPENAI_API_KEY;
    if (geminiKey) childEnv.GEMINI_API_KEY = geminiKey;
    else delete childEnv.GEMINI_API_KEY;
    if (requestedWorkspace) childEnv.AIGE_WORKSPACE = requestedWorkspace;

    let spawned;
    try {
      spawned = spawnImpl(executable, [
        "-m", "uvicorn", "app.main:app",
        "--host", "127.0.0.1", "--port", String(port)
      ], {
        cwd: orchestratorDir,
        env: childEnv,
        windowsHide: true,
        stdio: ["ignore", "ignore", "pipe"]
      });
    } catch {
      lastError = "Não foi possível iniciar o Python do Orchestrator. Verifique a instalação do AIGE.";
      return { running: false, managed: false, message: lastError };
    }

    const record = { process: spawned, exited: false, error: false, portInUse: false, workspaceRoot: requestedWorkspace || childEnv.AIGE_WORKSPACE || "" };
    child = record;
    if (spawned.stderr && typeof spawned.stderr.on === "function") {
      spawned.stderr.on("data", (chunk) => {
        const diagnostic = String(chunk).toLowerCase();
        if (diagnostic.includes("address already in use") || diagnostic.includes("eaddrinuse")) {
          record.portInUse = true;
        }
      });
    }
    spawned.once("exit", () => { record.exited = true; });
    spawned.once("error", () => { record.error = true; record.exited = true; });

    const deadline = Date.now() + startupTimeoutMs;
    while (Date.now() < deadline) {
      if (record.exited) {
        child = null;
        lastError = record.portInUse
          ? `A porta ${port} já está ocupada por outro processo. Feche o serviço conflitante ou altere a porta.`
          : "O Orchestrator encerrou antes de ficar pronto. Verifique o Python e as dependências.";
        return { running: false, managed: false, message: lastError };
      }
      if (await isHealthy()) {
        lastError = "";
        return { running: true, managed: true, workspaceRoot: record.workspaceRoot, workspaceConfigured: true, message: "Orchestrator iniciado e pronto." };
      }
      await sleep(pollIntervalMs);
    }

    if (record.exited) {
      child = null;
      lastError = record.portInUse
        ? "A porta ${port} já está ocupada por outro processo. Feche o serviço conflitante ou altere a porta."
        : "O Orchestrator encerrou durante a inicialização.";
    } else {
      lastError = "Tempo limite ao iniciar o Orchestrator. A porta pode estar ocupada ou há erro nas dependências.";
      try { spawned.kill(); } catch { /* best-effort cleanup of the child created above */ }
      record.exited = true;
      child = null;
    }
    return { running: false, managed: false, message: lastError };
  }

  async function stopForRestart() {
    const record = child;
    if (!record || record.exited) { child = null; return true; }
    try { record.process.kill(); } catch {
      lastError = "Não foi possível encerrar o Orchestrator antes de trocar a pasta de projetos."; 
      return false;
    }
    const deadline = Date.now() + Math.min(startupTimeoutMs, 5000);
    while (!record.exited && Date.now() < deadline) await sleep(50);
    if (!record.exited) {
      lastError = "O Orchestrator antigo ainda está encerrando. Aguarde alguns segundos e tente novamente."; 
      return false;
    }
    if (child === record) child = null;
    return true;
  }

  function stop() {
    if (!child || child.exited) {
      child = null;
      lastError = "Nenhum processo do Orchestrator iniciado por este Launcher está ativo.";
      return { running: false, managed: false, message: lastError };
    }
    try {
      child.process.kill();
      child = null;
      lastError = "Orchestrator encerrado pelo Launcher.";
      return { running: false, managed: false, message: lastError };
    } catch {
      lastError = "Não foi possível encerrar o processo iniciado pelo Launcher.";
      return { ...status(), message: lastError };
    }
  }

  return { start, stop, status };
}

module.exports = { createOrchestratorManager };
