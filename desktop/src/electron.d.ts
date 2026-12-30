export {};

declare global {
  interface Window {
    aige?: {
      checkOllama(): Promise<{ ok: boolean; message: string }>;
      getSettings(): Promise<{ defaultProvider: "ollama" | "gemini" | "openai" }>;
      setDefaultProvider(provider: "ollama" | "gemini" | "openai"): Promise<{ defaultProvider: "ollama" | "gemini" | "openai" }>;
      getAiKeyStatus(): Promise<{ openai: boolean; gemini: boolean; encryptionAvailable: boolean }>;
      saveAiKey(provider: "openai" | "gemini", key: string): Promise<{ openai: boolean; gemini: boolean; encryptionAvailable: boolean }>;
      removeAiKey(provider: "openai" | "gemini"): Promise<{ openai: boolean; gemini: boolean; encryptionAvailable: boolean }>;
      testAiKey(provider: "openai" | "gemini"): Promise<{ ok: boolean; message: string }>;
      getOrchestratorStatus(): Promise<{ running: boolean; managed: boolean; message: string; workspaceRoot?: string; workspaceConfigured?: boolean }>;
      startOrchestrator(workspaceRoot?: string): Promise<{ running: boolean; managed: boolean; message: string; workspaceRoot?: string; workspaceConfigured?: boolean }>;
      stopOrchestrator(): Promise<{ running: boolean; managed: boolean; message: string }>;
      orchestratorRequest(route: string, body: Record<string, unknown>): Promise<{ ok: boolean; status: number; data: any }>;
      getRuntimeStatus(): Promise<{ running: boolean; managed: boolean; message: string }>;
      startRuntime(projectConfigPath?: string, taskId?: string): Promise<{ running: boolean; managed: boolean; message: string; alreadyRunning?: boolean }>;
      stopRuntime(): Promise<{ running: boolean; managed: boolean; message: string }>;
      listProjects(): Promise<Array<{ name: string; root: string; workspaceRoot: string; configPath: string; defaultScene: string }>>;
      openProject(): Promise<{ canceled?: boolean; name?: string; root?: string; workspaceRoot?: string; configPath?: string; defaultScene?: string }>;
      chooseProjectCreateLocation(): Promise<{ canceled?: boolean; needsName?: boolean; parentDirectory?: string }>;
      createProject(parentDirectory: string, name: string): Promise<{ name: string; root: string; workspaceRoot: string; configPath: string; defaultScene: string }>;
    };
  }
}
