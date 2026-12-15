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
  const [appliedPatch, setAppliedPatch] = useState<Proposal | null>(null);
  const [rollingBack, setRollingBack] = useState(false);
  const [patchStatus, setPatchStatus] = useState("");
  const [buildPreview, setBuildPreview] = useState("");
  const [buildReady, setBuildReady] = useState(false);
  const [buildBusy, setBuildBusy] = useState(false);
  const [buildMessage, setBuildMessage] = useState("");
  const [buildDiagnostics, setBuildDiagnostics] = useState<Diagnostic[]>([]);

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

  async function previewBuild() {
    if (!project || buildBusy) return;
    setBuildBusy(true);
    setBuildReady(false);
    setBuildPreview("");
    setBuildMessage("Validando a configuração do CMake…");
    try {
      const response = await fetch(`${API}/api/projects/${encodeURIComponent(project)}/build-preview`);
      const data = await response.json();
      if (!response.ok) throw new Error((data as ApiError).detail || "Não foi possível preparar a compilação.");
      setBuildPreview((data.steps ?? []).map((step: { name: string; executable: string; arguments: string[]; timeout_seconds: number }) =>
        `${step.name.toUpperCase()} · ${step.executable} ${step.arguments.join(" ")}\nLimite: ${step.timeout_seconds}s`
      ).join("\n\n"));
      setBuildReady(true);
      setBuildMessage("Prévia pronta. Nenhum processo foi iniciado.");
    } catch (error) {
      setBuildMessage(error instanceof Error ? error.message : "Falha ao validar o build.");
    } finally { setBuildBusy(false); }
  }

  async function runApprovedBuild() {
    if (!project || !buildReady || buildBusy) return;
    const accepted = window.confirm(
      "APROVAR COMPILAÇÃO E TESTES?\n\nSerão executados somente os comandos CMake/CTest mostrados na prévia. O build pode executar regras já definidas no projeto. Continue apenas se confiar no código."
    );
    if (!accepted) return;
    setBuildBusy(true);
    setBuildReady(false);
    setBuildMessage("Compilando e executando testes aprovados…");
    setBuildDiagnostics([]);
    try {
      const response = await fetch(`${API}/api/projects/${encodeURIComponent(project)}/build`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ confirm: true })
      });
      const data = await response.json();
      if (!response.ok) throw new Error((data as ApiError).detail || "A compilação foi recusada.");
      const diagnostics = (data.steps ?? []).flatMap((step: { diagnostics?: Diagnostic[] }) => step.diagnostics ?? []);
      const errors = diagnostics.filter((item: Diagnostic) => ["error", "fatal error"].includes(item.severity.toLowerCase()));
      setBuildDiagnostics(diagnostics);
      if (errors.length) {
        const first = errors[0];
        const reportedPath = first.file || "";
        const absolutePath = /^[A-Za-z]:/.test(reportedPath) || reportedPath.startsWith("/");
        setSourcePath(absolutePath ? "" : reportedPath.replaceAll("\\", "/"));
        setErrorCode(first.code || "");
        setErrorLine(first.line ? String(first.line) : "");
        setErrorMessage(first.message || "");
        setPatchStatus(absolutePath
          ? `${errors.length} erro(s) encontrados. A localização retornada é absoluta; informe o caminho relativo ao projeto antes de gerar uma proposta.`
          : `${errors.length} erro(s) encontrados. O primeiro foi carregado no formulário para análise.`);
      }
      setBuildMessage(`Resultado: ${data.status}. ${diagnostics.length} diagnóstico(s) extraído(s). ${errors.length ? "Revise os erros abaixo." : "Nenhum erro estruturado encontrado."}`);
      setBuildPreview((data.steps ?? []).map((step: { name: string; status: string; exit_code?: number; duration_seconds?: number }) =>
        `${step.name.toUpperCase()}: ${step.status} · código ${step.exit_code ?? "—"} · ${step.duration_seconds ?? 0}s`
      ).join("\n"));
    } catch (error) {
      setBuildMessage(error instanceof Error ? error.message : "Falha durante a compilação.");
    } finally { setBuildBusy(false); }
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
        body: JSON.stringify({
          provider,
          diagnostics: buildDiagnostics.length ? buildDiagnostics.slice(0, 50) : [buildDiagnostic()]
        })
      });
      const data = await response.json();
      if (!response.ok) throw new Error((data as ApiError).detail || "Falha na análise.");
      const result = data.analysis;
      const diagnosticCount = buildDiagnostics.length ? Math.min(buildDiagnostics.length, 50) : 1;
      setDiagnosis([
        `Diagnósticos enviados: ${diagnosticCount}`,
        result.summary,
        ...(result.likely_causes ?? []).map((item: string) => `• ${item}`),
        ...(result.recommended_checks ?? []).map((item: string) => `Verificar: ${item}`),
        `Confiança: ${result.confidence}`
      ].join("\n"));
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
      `APROVAR ALTERAÇÃO?\n\nArquivo: ${proposal.path}\n\nIsso substituirá o arquivo original após criar um backup. A compilação não será executada automaticamente.`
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
      setAppliedPatch(data as Proposal);
      setPatchStatus("Alteração aplicada e backup criado. Execute uma compilação separadamente para validar; se ela falhar, você poderá restaurar o original.");
      setProposal(null);
    } catch (error) {
      setPatchStatus(error instanceof Error ? error.message : "Falha ao aplicar a proposta.");
    } finally { setApplying(false); }
  }

  async function rollbackAppliedPatch() {
    if (!appliedPatch || rollingBack) return;
    const accepted = window.confirm(
      "RESTAURAR ARQUIVO ORIGINAL?\n\nArquivo: " + appliedPatch.path + "\n\nA restauração só ocorrerá se o arquivo ainda estiver exatamente igual à versão aplicada pela IA."
    );
    if (!accepted) return;
    setRollingBack(true);
    setPatchStatus("Verificando a integridade do arquivo e do backup…");
    try {
      const response = await fetch(`${API}/api/patch-proposals/${encodeURIComponent(appliedPatch.proposal_id)}/rollback`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ confirm: true })
      });
      const data = await response.json();
      if (!response.ok) throw new Error((data as ApiError).detail || "A restauração foi recusada.");
      setAppliedPatch(null);
      setPatchStatus("Arquivo original restaurado com sucesso a partir do backup verificado.");
    } catch (error) {
      setPatchStatus(error instanceof Error ? error.message : "Falha ao restaurar o arquivo original.");
    } finally { setRollingBack(false); }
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
              <select id="project" value={project} onChange={event => { setProject(event.target.value); setProposal(null); setAppliedPatch(null); }} disabled={!apiOnline || loadingProjects || projects.length === 0}>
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
            <div className="build-controls">
              <div><b>BUILD E TESTES DO PROJETO</b><small>Prévia segura primeiro; execução somente após confirmação explícita.</small></div>
              <div className="build-actions">
                <button className="secondary" onClick={() => void previewBuild()} disabled={!apiOnline || !project || buildBusy}>
                  {buildBusy ? "Aguarde…" : "Preparar prévia"}
                </button>
                <button className="send" onClick={() => void runApprovedBuild()} disabled={!buildReady || buildBusy}>
                  <Play size={14} /> Aprovar build e testes
                </button>
              </div>
              {buildMessage && <p>{buildMessage}</p>}
              {buildPreview && <pre>{buildPreview}</pre>}
              {buildDiagnostics.length > 0 && <small>{buildDiagnostics.length} diagnóstico(s) detectado(s); o primeiro erro foi transferido para o formulário.</small>}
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
                    {diagnosing ? "Analisando…" : (buildDiagnostics.length ? "Analisar todos os diagnósticos" : "Analisar erro")}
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
                </>}                {appliedPatch && <>
                  <div className="proposal-meta"><b>Alteração aplicada: {appliedPatch.path}</b><small>Backup original disponível e verificado pelo servidor.</small></div>
                  <button className="secondary" onClick={() => void rollbackAppliedPatch()} disabled={rollingBack}>
                    {rollingBack ? "Restaurando…" : "Restaurar arquivo original"}
                  </button>
                  <small className="task-note">A restauração exige confirmação e será recusada se alguém tiver alterado o arquivo depois da aplicação.</small>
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
