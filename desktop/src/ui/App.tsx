import { useEffect, useState } from "react";
import {
  Bot, Box, Code2, FolderOpen, Play, Settings, Sparkles, Terminal,
  RefreshCw, Wifi, WifiOff, ShieldCheck, FileCode2, Wrench
} from "lucide-react";

const API = "http://127.0.0.1:8765";

type ProjectResponse = { projects?: string[] };
type TaskResponse = { task_id?: string; message?: string; detail?: string };
type Diagnostic = {
  tool: string; severity: string; file: string; line?: number;
  column?: number; code?: string; message: string;
};
type Proposal = {
  proposal_id: string; path: string; summary: string; status: string;
  diff: string; note?: string;
};
type ApiError = { detail?: string };

export default function App() {
  const [prompt, setPrompt] = useState("");
  const [projects, setProjects] = useState<string[]>([]);
  const [project, setProject] = useState("");
  const [apiOnline, setApiOnline] = useState(false);
  const [loadingProjects, setLoadingProjects] = useState(true);
  const [sending, setSending] = useState(false);
  const [status, setStatus] = useState("Conectando ao orquestrador local…");

  const [sourcePath, setSourcePath] = useState("");
  const [errorMessage, setErrorMessage] = useState("");
  const [errorCode, setErrorCode] = useState("");
  const [errorLine, setErrorLine] = useState("");
  const [provider, setProvider] = useState<"mock" | "openai">("openai");
  const [diagnosing, setDiagnosing] = useState(false);
  const [proposing, setProposing] = useState(false);
  const [applying, setApplying] = useState(false);
  const [diagnosis, setDiagnosis] = useState("");
  const [proposal, setProposal] = useState<Proposal | null>(null);
  const [patchStatus, setPatchStatus] = useState("");

  async function refreshProjects() {
    setLoadingProjects(true);
    try {
      const [healthResponse, projectsResponse] = await Promise.all([
        fetch(`${API}/health`),
        fetch(`${API}/api/projects`)
      ]);
      if (!healthResponse.ok || !projectsResponse.ok) {
        throw new Error("O serviço local respondeu com erro.");
      }
      const data = await projectsResponse.json() as ProjectResponse;
      const available = Array.isArray(data.projects) ? data.projects : [];
      setProjects(available);
      setProject(current => available.includes(current) ? current : (available[0] ?? ""));
      setApiOnline(true);
      setStatus(available.length
        ? "Orquestrador conectado. Selecione um projeto para registrar uma tarefa."
        : "Orquestrador conectado, mas nenhum projeto foi encontrado no workspace configurado.");
    } catch {
      setApiOnline(false);
      setProjects([]);
      setProject("");
      setStatus("Orquestrador offline. Inicie o serviço Python e confira AIGE_WORKSPACE.");
    } finally {
      setLoadingProjects(false);
    }
  }

  useEffect(() => { void refreshProjects(); }, []);

  async function submit() {
    if (!prompt.trim() || !project || sending) return;
    setSending(true);
    setStatus("Registrando tarefa no projeto…");
    try {
      const response = await fetch(`${API}/api/tasks`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ project, instruction: prompt.trim() })
      });
      const data = await response.json() as TaskResponse;
      if (!response.ok) throw new Error(data.detail || "Não foi possível registrar a tarefa.");
      setStatus(`Tarefa ${data.task_id ?? "criada"} registrada. Ela está na fila; o plano ainda precisa ser gerado e aprovado.`);
      setPrompt("");
    } catch (error) {
      setStatus(error instanceof Error ? error.message : "Falha ao registrar tarefa.");
    } finally { setSending(false); }
  }

  function buildDiagnostic(): Diagnostic {
    const line = errorLine.trim() ? Number(errorLine) : undefined;
    return {
      tool: "manual",
      severity: "error",
      file: sourcePath.trim(),
      ...(line && Number.isInteger(line) && line > 0 ? { line } : {}),
      ...(errorCode.trim() ? { code: errorCode.trim() } : {}),
      message: errorMessage.trim()
    };
  }

  async function analyzeError() {
    if (!errorMessage.trim() || diagnosing) return;
    setDiagnosing(true);
    setDiagnosis("");
    setProposal(null);
    setPatchStatus("");
    try {
      const response = await fetch(`${API}/api/build-diagnostics/analyze`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ provider, diagnostics: [buildDiagnostic()] })
      });
      const data = await response.json();
      if (!response.ok) throw new Error((data as ApiError).detail || "Falha na análise.");
      const result = data.analysis;
      setDiagnosis([
        result.summary,
        ...(result.likely_causes ?? []).map((item: string) => `• ${item}`),
        ...(result.recommended_checks ?? []).map((item: string) => `Verificar: ${item}`),
        `Confiança: ${result.confidence}`
      ].join("\\n"));
    } catch (error) {
      setDiagnosis(error instanceof Error ? error.message : "Falha na análise.");
    } finally { setDiagnosing(false); }
  }

  async function createProposal() {
    if (!project || !sourcePath.trim() || !errorMessage.trim() || proposing) return;
    setProposing(true);
    setProposal(null);
    setPatchStatus("A IA está preparando uma proposta. O arquivo original não será alterado.");
    try {
      const response = await fetch(`${API}/api/projects/${encodeURIComponent(project)}/build-diagnostics/propose-patch`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ path: sourcePath.trim(), provider, diagnostic: buildDiagnostic() })
      });
      const data = await response.json();
      if (!response.ok) throw new Error((data as ApiError).detail || "Não foi possível criar a proposta.");
      setProposal(data.proposal as Proposal);
      setPatchStatus("Proposta criada. Revise cada linha antes de aprovar.");
    } catch (error) {
      setPatchStatus(error instanceof Error ? error.message : "Falha ao criar proposta.");
    } finally { setProposing(false); }
  }

  async function approveProposal() {
    if (!proposal || applying) return;
    const accepted = window.confirm(
      `APROVAR ALTERAÇÃO?\\n\\nArquivo: ${proposal.path}\\n\\nIsso substituirá o arquivo original após criar um backup. A compilação não será executada automaticamente.`
    );
    if (!accepted) return;
    setApplying(true);
    setPatchStatus("Aplicando após sua confirmação…");
    try {
      const response = await fetch(`${API}/api/patch-proposals/${encodeURIComponent(proposal.proposal_id)}/approve`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ confirm: true })
      });
      const data = await response.json();
      if (!response.ok) throw new Error((data as ApiError).detail || "A aprovação foi recusada.");
      setPatchStatus("Alteração aplicada e backup criado. Execute uma compilação separadamente para validar.");
      setProposal(null);
    } catch (error) {
      setPatchStatus(error instanceof Error ? error.message : "Falha ao aplicar a proposta.");
    } finally { setApplying(false); }
  }

  return (
    <main className="shell">
      <header className="top">
        <div className="brand">
          <span className="logo"><Box /></span>
          <div><b>AIGE</b><small>AI GAME ENGINE · v0.2</small></div>
        </div>
        <span className={apiOnline ? "local online" : "local offline"}>
          {apiOnline ? <Wifi size={13} /> : <WifiOff size={13} />}
          {apiOnline ? "ORQUESTRADOR CONECTADO" : "ORQUESTRADOR OFFLINE"}
        </span>
      </header>

      <div className="body">
        <aside>
          <p>WORKSPACE</p>
          <div className="nav-item selected"><FolderOpen /> Projetos</div>
          <div className="nav-item disabled" title="Integração ainda em desenvolvimento"><Box /> Cena 3D</div>
          <div className="nav-item disabled" title="Integração ainda em desenvolvimento"><Code2 /> Scripts Lua</div>
          <div className="nav-item disabled" title="Integração ainda em desenvolvimento"><Terminal /> Console</div>
          <div className="nav-item settings disabled" title="Em desenvolvimento"><Settings /> Configurações</div>
        </aside>

        <section className="content">
          <div className="intro">
            <div>
              <label>ESTÚDIO DE DESENVOLVIMENTO</label>
              <h1>Vamos construir mundos.</h1>
              <p>Uma engine independente, com C++20, Lua 5.4 e assistência por IA.</p>
            </div>
            <button className="run" disabled title="O runtime é executado pelo editor nativo C++">
              <Play /> Runtime nativo
            </button>
          </div>

          <div className="panels">
            <div className="viewport">
              <div className="bar"><span>◈ VISUALIZAÇÃO</span><span>EDITOR NATIVO · OPENGL 3.3</span></div>
              <div className="scene">
                <div className="cube"><Box size={48} /></div>
                <h2>Prévia da interface desktop</h2>
                <p>A viewport 3D funcional está no editor nativo C++.</p>
                <small>ESTA ÁREA É ILUSTRATIVA · NÃO É UMA CENA RENDERIZADA</small>
              </div>
            </div>

            <div className="ai">
              <div className="ai-heading">
                <h3><Sparkles /> AI CONTROL CENTER</h3>
                <button className="refresh" onClick={() => void refreshProjects()} disabled={loadingProjects} title="Atualizar conexão e projetos">
                  <RefreshCw size={15} />
                </button>
              </div>
              <div className="agent">
                <span className="bubble"><Bot /></span>
                <div><b>OpenAI</b><small>Planejamento e análise via orquestrador</small></div>
                <em>BACKEND</em>
              </div>
              <div className="status">
                <b>STATUS DO PROJETO</b>
                <p>{status}</p>
              </div>

              <label htmlFor="project">PROJETO DO WORKSPACE</label>
              <select id="project" value={project} onChange={event => { setProject(event.target.value); setProposal(null); }} disabled={!apiOnline || loadingProjects || projects.length === 0}>
                {projects.length === 0
                  ? <option value="">Nenhum projeto disponível</option>
                  : projects.map(name => <option key={name} value={name}>{name}</option>)}
              </select>

              <label htmlFor="prompt">DESCREVA SUA IDEIA</label>
              <textarea id="prompt" value={prompt} onChange={event => setPrompt(event.target.value)} placeholder="Ex.: Crie uma cena 3D com um personagem em terceira pessoa…" />
              <button className="send" onClick={() => void submit()} disabled={!apiOnline || !project || !prompt.trim() || sending}>
                <Sparkles /> {sending ? "Registrando…" : "Registrar tarefa"}
              </button>
              <small className="task-note">Registrar uma tarefa não executa alterações. A geração do plano e a aprovação continuam sendo etapas separadas.</small>
            </div>
          </div>

          <section className="diagnostics">
            <div className="diagnostics-title">
              <div><h2><Wrench size={18} /> Diagnóstico e correção assistida</h2><p>Envie um erro, revise a análise e só aplique uma correção após conferir o diff.</p></div>
              <span><ShieldCheck size={14} /> APROVAÇÃO MANUAL</span>
            </div>
            <div className="diagnostics-grid">
              <div className="diagnostic-form">
                <label htmlFor="sourcePath">CAMINHO DO ARQUIVO NO PROJETO</label>
                <input id="sourcePath" value={sourcePath} onChange={e => setSourcePath(e.target.value)} placeholder="ex.: engine/src/Player.cpp" />
                <div className="diagnostic-row">
                  <div><label htmlFor="errorCode">CÓDIGO</label><input id="errorCode" value={errorCode} onChange={e => setErrorCode(e.target.value)} placeholder="C2065" /></div>
                  <div><label htmlFor="errorLine">LINHA</label><input id="errorLine" inputMode="numeric" value={errorLine} onChange={e => setErrorLine(e.target.value)} placeholder="42" /></div>
                </div>
                <label htmlFor="errorMessage">MENSAGEM DO COMPILADOR</label>
                <textarea id="errorMessage" className="error-input" value={errorMessage} onChange={e => setErrorMessage(e.target.value)} placeholder="Cole aqui a mensagem completa do erro…" />
                <label htmlFor="provider">PROVEDOR DE IA</label>
                <select id="provider" value={provider} onChange={e => setProvider(e.target.value as "mock" | "openai")}>
                  <option value="openai">OpenAI (requer OPENAI_API_KEY no Orchestrator)</option>
                  <option value="mock">Mock (teste seguro, não gera correção)</option>
                </select>
                <div className="diagnostic-actions">
                  <button className="secondary" onClick={() => void analyzeError()} disabled={!apiOnline || !errorMessage.trim() || diagnosing}>
                    {diagnosing ? "Analisando…" : "Analisar erro"}
                  </button>
                  <button className="send" onClick={() => void createProposal()} disabled={!apiOnline || !project || !sourcePath.trim() || !errorMessage.trim() || proposing}>
                    <FileCode2 size={15} /> {proposing ? "Preparando…" : "Gerar proposta"}
                  </button>
                </div>
              </div>
              <div className="review-panel">
                <b>ANÁLISE DA IA</b>
                <pre className="analysis-output">{diagnosis || "A análise aparecerá aqui. Nenhum arquivo é alterado nesta etapa."}</pre>
                {patchStatus && <p className="patch-status">{patchStatus}</p>}
                {proposal && <>
                  <div className="proposal-meta"><b>{proposal.path}</b><small>{proposal.summary}</small></div>
                  <b>DIFF PARA REVISÃO</b>
                  <pre className="diff-output">{proposal.diff}</pre>
                  <button className="approve" onClick={() => void approveProposal()} disabled={applying}>
                    <ShieldCheck size={15} /> {applying ? "Aplicando…" : "Aprovar e aplicar alteração"}
                  </button>
                  <small className="task-note">A aprovação cria backup e altera somente este arquivo. A compilação exige outra ação separada.</small>
                </>}
              </div>
            </div>
          </section>

          <footer><span>● AIGE · DESENVOLVIMENTO</span><span>C++20 · LUA 5.4 · PYTHON · REACT</span></footer>
        </section>
      </div>
    </main>
  );
}
