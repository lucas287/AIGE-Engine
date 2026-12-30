export {};

declare global {
  interface Window {
    aige?: {
      getAiKeyStatus(): Promise<{ openai: boolean; gemini: boolean; encryptionAvailable: boolean }>;
      saveAiKey(provider: "openai" | "gemini", key: string): Promise<{ openai: boolean; gemini: boolean; encryptionAvailable: boolean }>;
      removeAiKey(provider: "openai" | "gemini"): Promise<{ openai: boolean; gemini: boolean; encryptionAvailable: boolean }>;
      testAiKey(provider: "openai" | "gemini"): Promise<{ ok: boolean; message: string }>;
      getOrchestratorStatus(): Promise<{ running: boolean; managed: boolean; message: string }>;
      startOrchestrator(): Promise<{ running: boolean; managed: boolean; message: string }>;
      stopOrchestrator(): Promise<{ running: boolean; managed: boolean; message: string }>;
    };
  }
}
