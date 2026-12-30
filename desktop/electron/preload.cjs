const { contextBridge, ipcRenderer } = require("electron");

contextBridge.exposeInMainWorld("aige", {
  checkOllama: () => ipcRenderer.invoke("aige:providers:check-ollama"),
  getSettings: () => ipcRenderer.invoke("aige:settings:read"),
  setDefaultProvider: (provider) => ipcRenderer.invoke("aige:settings:default-provider", provider),
  getAiKeyStatus: () => ipcRenderer.invoke("aige:ai-keys:status"),
  saveAiKey: (provider, key) => ipcRenderer.invoke("aige:ai-keys:save", provider, key),
  removeAiKey: (provider) => ipcRenderer.invoke("aige:ai-keys:remove", provider),
  testAiKey: (provider) => ipcRenderer.invoke("aige:ai-keys:test", provider),
  getOrchestratorStatus: () => ipcRenderer.invoke("aige:orchestrator:status"),
  startOrchestrator: (workspaceRoot) => ipcRenderer.invoke("aige:orchestrator:start", workspaceRoot),
  stopOrchestrator: () => ipcRenderer.invoke("aige:orchestrator:stop"),
  orchestratorRequest: (route, body) => ipcRenderer.invoke("aige:orchestrator:request", route, body),
  getRuntimeStatus: () => ipcRenderer.invoke("aige:runtime:status"),
  startRuntime: (projectConfigPath, taskId) => ipcRenderer.invoke("aige:runtime:start", projectConfigPath, taskId),
  stopRuntime: () => ipcRenderer.invoke("aige:runtime:stop"),
  listProjects: () => ipcRenderer.invoke("aige:projects:list"),
  openProject: () => ipcRenderer.invoke("aige:projects:open"),
  chooseProjectCreateLocation: () => ipcRenderer.invoke("aige:projects:choose-create-location"),
  createProject: (parentDirectory, name) => ipcRenderer.invoke("aige:projects:create", parentDirectory, name)
});
