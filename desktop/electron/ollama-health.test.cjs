const test = require("node:test");
const assert = require("node:assert/strict");
const { createOllamaHealthCheck } = require("./ollama-health.cjs");

test("reports a healthy Ollama service with the required model", async () => {
  let requested;
  const check = createOllamaHealthCheck({ fetchImpl: async (url, options) => { requested = { url, options }; return { ok: true, status: 200, json: async () => ({ models: [{ name: "llama3.1:8b" }] }) }; } });
  const result = await check();
  assert.equal(result.ok, true);
  assert.match(result.message, /está ativo/);
  assert.equal(requested.url, "http://127.0.0.1:11434/api/tags");
  assert.equal(requested.options.method, "GET");
});

test("accepts quantized variants of the configured Llama model", async () => {
  const check = createOllamaHealthCheck({ fetchImpl: async () => ({ ok: true, status: 200, json: async () => ({ models: [{ name: "llama3.1:8b-instruct-q4_K_M" }] }) }) });
  assert.equal((await check()).ok, true);
});

test("explains when Ollama is running but the expected model is missing", async () => {
  const check = createOllamaHealthCheck({ fetchImpl: async () => ({ ok: true, status: 200, json: async () => ({ models: [{ name: "mistral:7b" }] }) }) });
  const result = await check();
  assert.equal(result.ok, false);
  assert.match(result.message, /llama3.1:8b não está instalado/);
  assert.match(result.message, /mistral:7b/);
});

test("distinguishes an active Ollama service with no installed models", async () => {
  const check = createOllamaHealthCheck({ fetchImpl: async () => ({ ok: true, status: 200, json: async () => ({ models: [] }) }) });
  assert.match((await check()).message, /não há modelos instalados/);
});

test("returns a useful message when Ollama is unavailable or returns invalid data", async () => {
  const offline = createOllamaHealthCheck({ fetchImpl: async () => { throw new Error("connection refused"); } });
  assert.match((await offline()).message, /Ollama não respondeu/);
  const invalid = createOllamaHealthCheck({ fetchImpl: async () => ({ ok: true, status: 200, json: async () => { throw new Error("bad json"); } }) });
  assert.match((await invalid()).message, /resposta inválida/);
});
