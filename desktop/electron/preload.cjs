const { contextBridge, ipcRenderer } = require("electron");

contextBridge.exposeInMainWorld("aige", {
  getAiKeyStatus: () => ipcRenderer.invoke("aige:ai-keys:status"),
  saveAiKey: (provider, key) => ipcRenderer.invoke("aige:ai-keys:save", provider, key),
  removeAiKey: (provider) => ipcRenderer.invoke("aige:ai-keys:remove", provider),
  testAiKey: (provider) => ipcRenderer.invoke("aige:ai-keys:test", provider),
  getOrchestratorStatus: () => ipcRenderer.invoke("aige:orchestrator:status"),
  startOrchestrator: () => ipcRenderer.invoke("aige:orchestrator:start"),
  stopOrchestrator: () => ipcRenderer.invoke("aige:orchestrator:stop"),
  getRuntimeStatus: () => ipcRenderer.invoke("aige:runtime:status"),
  startRuntime: () => ipcRenderer.invoke("aige:runtime:start"),
  stopRuntime: () => ipcRenderer.invoke("aige:runtime:stop"),\n  listProjects: () => ipcRenderer.invoke("aige:projects:list"),\n  openProject: () => ipcRenderer.invoke("aige:projects:open"),\n  chooseProjectCreateLocation: () => ipcRenderer.invoke("aige:projects:choose-create-location"),\n  createProject: (parentDirectory, name) => ipcRenderer.invoke("aige:projects:create", parentDirectory, name)
});
