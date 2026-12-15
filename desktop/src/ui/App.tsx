import { useEffect, useState } from "react";
import {
  Bot, Box, Code2, FolderOpen, Play, Settings, Sparkles, Terminal,
  RefreshCw, Wifi, WifiOff
} from "lucide-react";

const API = "http://127.0.0.1:8765";

type ProjectResponse = { projects?: string[] };
type TaskResponse = { task_id?: string; message?: string; detail?: string };

export default function App() {
  const [prompt, setPrompt] = useState("");
  const [projects, setProjects] = useState<string[]>([]);
  const [project, setProject] = useState("");
  const [apiOnline, setApiOnline] = useState(false);
  const [loadingProjects, setLoadingProjects] = useState(true);
  const [sending, setSending] = useState(false);
  const [status, setStatus] = useState("Conectando ao orquestrador local…");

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

  useEffect(() => {
    void refreshProjects();
  }, []);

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
      if (!response.ok) {
        throw new Error(data.detail || "Não foi possível registrar a tarefa.");
      }
      setStatus(`Tarefa ${data.task_id ?? "criada"} registrada. Ela está na fila; o plano ainda precisa ser gerado e aprovado.`);
      setPrompt("");
    } catch (error) {
      setStatus(error instanceof Error ? error.message : "Falha ao registrar tarefa.");
    } finally {
      setSending(false);
    }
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
                <div><b>OpenAI</b><small>Planejamento via orquestrador</small></div>
                <em>DISPONÍVEL NO BACKEND</em>
              </div>
              <div className="agent">
                <span className="bubble claude">A</span>
                <div><b>Anthropic</b><small>Provider alternativo</small></div>
                <em>NÃO IMPLEMENTADO</em>
              </div>

              <div className="status">
                <b>STATUS DO PROJETO</b>
                <p>{status}</p>
              </div>

              <label htmlFor="project">PROJETO DO WORKSPACE</label>
              <select id="project" value={project} onChange={event => setProject(event.target.value)} disabled={!apiOnline || loadingProjects || projects.length === 0}>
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

          <footer><span>● AIGE · DESENVOLVIMENTO</span><span>C++20 · LUA 5.4 · PYTHON · REACT</span></footer>
        </section>
      </div>
    </main>
  );
}
