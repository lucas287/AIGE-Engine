const { app, BrowserWindow, Menu, ipcMain, safeStorage, dialog } = require("electron");
const { spawn } = require("node:child_process");
const path = require("node:path");
const { createKeyStore } = require("./key-store.cjs");
const { createOrchestratorManager } = require("./orchestrator-manager.cjs");
const { createRuntimeManager } = require("./runtime-manager.cjs");
const { createOrchestratorApi } = require("./orchestrator-api.cjs");
const { createProjectManager } = require("./project-manager.cjs");
const { createSettingsStore } = require("./settings-store.cjs");
const { createOllamaHealthCheck } = require("./ollama-health.cjs");
const { resolveChannelConfig } = require("./channel-config.cjs");
const packageMetadata = require("../package.json");

const channelConfig = resolveChannelConfig(app.getName(), packageMetadata.aigeChannel || process.env.AIGE_CHANNEL);
if (channelConfig.channel === "beta") {
  app.setPath("userData", path.join(app.getPath("appData"), channelConfig.userDataDirectory));
}

let keyStore;
let orchestrator;
let runtimeManager;
let projectManager;
let orchestratorApi;
let settingsStore;
let checkOllama;

function createWindow() {
  const win = new BrowserWindow({
    width: 1500, height: 950, minWidth: 1100, minHeight: 700,
    backgroundColor: "#101116",
    icon: path.join(__dirname, "..", "build", "icon.ico"),
    autoHideMenuBar: true,
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      preload: path.join(__dirname, "preload.cjs")
    }
  });
  if (app.isPackaged) win.loadFile(path.join(__dirname, "..", "dist", "index.html"));
  else win.loadURL(process.env.VITE_DEV_SERVER_URL || "http://127.0.0.1:5173");
}

function registerAiKeyHandlers() {
  keyStore = createKeyStore({
    safeStorage,
    filePath: path.join(app.getPath("userData"), "secure", "ai-credentials.json")
  });
  const repoRoot = app.isPackaged ? process.resourcesPath : path.resolve(__dirname, "..", "..");
  const packagedOrchestrator = app.isPackaged ? path.join(process.resourcesPath, "orchestrator") : undefined;
  const packagedPython = app.isPackaged ? path.join(process.resourcesPath, "python", "python.exe") : undefined;
  const packagedRuntime = app.isPackaged ? path.join(process.resourcesPath, "runtime", "aige_runtime.exe") : undefined;
  orchestrator = createOrchestratorManager({ spawnImpl: spawn, keyStore, repoRoot, orchestratorDir: packagedOrchestrator, pythonPath: packagedPython, port: channelConfig.orchestratorPort });
  orchestratorApi = createOrchestratorApi({ baseUrl: channelConfig.orchestratorBaseUrl });
  runtimeManager = createRuntimeManager({ spawnImpl: spawn, repoRoot, executablePath: packagedRuntime, workingDirectory: app.isPackaged ? path.join(process.resourcesPath, "runtime") : repoRoot });
  projectManager = createProjectManager({ dialog, storagePath: path.join(app.getPath("userData"), "recent-projects.json") });
  settingsStore = createSettingsStore({ filePath: path.join(app.getPath("userData"), "launcher-settings.json") });
  checkOllama = createOllamaHealthCheck();

  ipcMain.handle("aige:providers:check-ollama", () => checkOllama());
  ipcMain.handle("aige:settings:read", () => settingsStore.read());
  ipcMain.handle("aige:settings:default-provider", (_event, provider) => settingsStore.saveDefaultProvider(provider));
  ipcMain.handle("aige:ai-keys:status", () => keyStore.status());
  ipcMain.handle("aige:ai-keys:save", (_event, provider, key) => keyStore.save(provider, key));
  ipcMain.handle("aige:ai-keys:remove", (_event, provider) => keyStore.remove(provider));
  ipcMain.handle("aige:ai-keys:test", async (_event, provider) => {
    const key = keyStore.readKey(provider);
    if (!key) return { ok: false, message: "Salve uma chave antes de testar a conexão." };
    try {
      const url = provider === "openai"
        ? "https://api.openai.com/v1/models"
        : provider === "gemini"
          ? "https://generativelanguage.googleapis.com/v1beta/models"
          : null;
      if (!url) return { ok: false, message: "Provedor não suportado." };
      const headers = provider === "openai"
        ? { Authorization: `Bearer ${key}` }
        : { "x-goog-api-key": key };
      const response = await fetch(url, { method: "GET", headers, signal: AbortSignal.timeout(15000) });
      if (response.ok) return { ok: true, message: "Conexão validada com sucesso." };
      if (response.status === 401 || response.status === 403) {
        return { ok: false, message: "A API recusou a chave. Confira se ela está correta e habilitada." };
      }
      return { ok: false, message: `O provedor respondeu com HTTP ${response.status}. Verifique a conta e os limites da API.` };
    } catch {
      return { ok: false, message: "Não foi possível conectar ao provedor. Verifique a internet e tente novamente." };
    }
  });

  ipcMain.handle("aige:orchestrator:status", () => orchestrator.status());
  ipcMain.handle("aige:orchestrator:start", (_event, workspaceRoot) => orchestrator.start(workspaceRoot));
  ipcMain.handle("aige:orchestrator:stop", () => orchestrator.stop());
  ipcMain.handle("aige:orchestrator:request", (_event, route, body) => orchestratorApi.request(route, body));
  ipcMain.handle("aige:runtime:status", () => runtimeManager.status());
  ipcMain.handle("aige:runtime:start", (_event, projectConfigPath, taskId) => runtimeManager.start(projectConfigPath, taskId));
  ipcMain.handle("aige:runtime:stop", () => runtimeManager.stop());
  ipcMain.handle("aige:projects:list", () => projectManager.list());
  ipcMain.handle("aige:projects:open", () => projectManager.openExisting());
  ipcMain.handle("aige:projects:choose-create-location", () => projectManager.createNew());
  ipcMain.handle("aige:projects:create", (_event, parentDirectory, name) => projectManager.createProject({ parentDirectory, name }));
}

app.whenReady().then(() => {
  // Electron's generated File/Edit/View menu is not part of the AIGE UI.
  // The Launcher provides its own Portuguese interface and should open without
  // an unrelated native menu bar.
  Menu.setApplicationMenu(null);
  registerAiKeyHandlers();
  createWindow();
});
app.on("before-quit", () => {
  if (orchestrator) orchestrator.stop();
  if (runtimeManager) runtimeManager.stop();
});
app.on("window-all-closed", () => { if (process.platform !== "darwin") app.quit(); });
