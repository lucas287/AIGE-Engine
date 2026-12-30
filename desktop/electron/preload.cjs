const { contextBridge, ipcRenderer } = require("electron");

contextBridge.exposeInMainWorld("aige", {
  getAiKeyStatus: () => ipcRenderer.invoke("aige:ai-keys:status"),
  saveAiKey: (provider, key) => ipcRenderer.invoke("aige:ai-keys:save", provider, key),
  removeAiKey: (provider) => ipcRenderer.invoke("aige:ai-keys:remove", provider),
  testAiKey: (provider) => ipcRenderer.invoke("aige:ai-keys:test", provider)
});
