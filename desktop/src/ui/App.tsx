import { useEffect, useState } from "react";
import { Bot, Box, FolderOpen, Play, Settings, Sparkles, Eye, EyeOff, KeyRound, CheckCircle2, CircleAlert, Trash2, Wifi, Square, Plus, ArrowUpRight, Clock3, FolderPlus, LayoutDashboard, Cpu, ChevronRight } from "lucide-react";

type Provider = "openai" | "gemini";
type AiProvider = Provider | "ollama";
type PlannedAction = { type: string; name?: string; entity_id?: string; script_path?: string };
type KeyStatus = { openai: boolean; gemini: boolean; encryptionAvailable: boolean };
type ServiceStatus = { running: boolean; managed: boolean; message: string; workspaceRoot?: string; workspaceConfigured?: boolean };
type Project = { name: string; root: string; workspaceRoot: string; configPath: string; defaultScene: string };
const providerNames: Record<Provider, string> = { openai: "OpenAI", gemini: "Google Gemini" };

export default function App() {
 const [prompt,setPrompt]=useState("");
 const [aiProvider,setAiProvider]=useState<AiProvider>("ollama");
 const [pendingTaskId,setPendingTaskId]=useState("");
 const [pendingActions,setPendingActions]=useState<PlannedAction[]>([]);
 const [aiBusy,setAiBusy]=useState(false);
 const [ollamaCheck,setOllamaCheck]=useState<{ok:boolean;message:string}|null>(null);
 const [ollamaChecking,setOllamaChecking]=useState(false);
 const [status,setStatus]=useState("AIGE pronta para criar.");
 const [page,setPage]=useState<"workspace"|"settings">("workspace");
 const [keys,setKeys]=useState<KeyStatus>({openai:false,gemini:false,encryptionAvailable:false});
 const [drafts,setDrafts]=useState<Record<Provider,string>>({openai:"",gemini:""});
 const [visible,setVisible]=useState<Record<Provider,boolean>>({openai:false,gemini:false});
 const [busy,setBusy]=useState<Provider|null>(null);
 const [notice,setNotice]=useState("");
 const [service,setService]=useState<ServiceStatus>({running:false,managed:false,message:"Orchestrator ainda não iniciado."});
 const [serviceBusy,setServiceBusy]=useState(false);
 const [runtimeMessage,setRuntimeMessage]=useState("Editor nativo pronto para iniciar.");
 const [runtimeBusy,setRuntimeBusy]=useState(false);
 const [projects,setProjects]=useState<Project[]>([]);
 const [activeProject,setActiveProject]=useState<Project|null>(null);
 const [projectBusy,setProjectBusy]=useState(false);
 const [projectMessage,setProjectMessage]=useState("Crie ou abra seu primeiro projeto AIGE.");

 useEffect(()=>{ void loadLauncherSettings(); void refreshServiceStatus(); void refreshProjects(); },[]);
 async function refreshProjects(){try{const items=await window.aige?.listProjects();if(items){setProjects(items);if(!activeProject&&items.length)setActiveProject(items[0]);}}catch{setProjectMessage("Não foi possível carregar os projetos recentes.");}}
 async function openProject(){setProjectBusy(true);try{const next=await window.aige?.openProject();if(next&&!next.canceled&&next.root){setActiveProject(next as Project);setProjectMessage("Projeto aberto no Launcher.");await refreshProjects();}}catch(error){setProjectMessage(error instanceof Error?error.message:"Falha ao abrir projeto.");}finally{setProjectBusy(false);}}
 async function createProject(){setProjectBusy(true);try{const location=await window.aige?.chooseProjectCreateLocation();if(!location||location.canceled||!location.parentDirectory)return;const name=window.prompt("Nome do novo projeto AIGE:","Meu Jogo");if(!name)return;const next=await window.aige?.createProject(location.parentDirectory,name);if(next){setActiveProject(next);setProjectMessage("Projeto criado e selecionado.");await refreshProjects();}}catch(error){setProjectMessage(error instanceof Error?error.message:"Falha ao criar projeto.");}finally{setProjectBusy(false);}}
 async function loadLauncherSettings(){
  let savedKeys:KeyStatus|undefined;
  try{savedKeys=await window.aige?.getAiKeyStatus();if(savedKeys)setKeys(savedKeys);}
  catch{setNotice("Não foi possível consultar o armazenamento seguro de chaves.");}
  try{
   const settings=await window.aige?.getSettings();
   if(settings){const requested=settings.defaultProvider;const available=requested==="ollama"||(requested==="openai"&&savedKeys?.openai)||(requested==="gemini"&&savedKeys?.gemini);const resolved=available?requested:"ollama";setAiProvider(resolved);if(resolved!==requested)await window.aige?.setDefaultProvider(resolved);}
  }catch{setAiProvider("ollama");setNotice("Não foi possível carregar as preferências. Ollama continua selecionado.");}
 }
 async function changeAiProvider(provider:AiProvider){
  if(provider!=="ollama"&&!keys[provider]){setStatus("Configure a chave API desse provedor antes de selecioná-lo.");return;}
  setAiProvider(provider);
  try{await window.aige?.setDefaultProvider(provider);}catch{setNotice("A preferência não pôde ser salva. Ela será redefinida na próxima abertura.");}
 }

 async function testOllama(){
  setOllamaChecking(true);setOllamaCheck(null);
  try{const result=await window.aige?.checkOllama();if(!result)throw new Error("Diagnóstico disponível somente no aplicativo desktop.");setOllamaCheck(result);}
  catch(error){setOllamaCheck({ok:false,message:error instanceof Error?error.message:"Não foi possível verificar o Ollama."});}
  finally{setOllamaChecking(false);}
 }

 async function refreshKeyStatus(){if(!window.aige){setNotice("Configuração segura disponível somente no aplicativo desktop.");return;}try{setKeys(await window.aige.getAiKeyStatus());}catch{setNotice("Não foi possível consultar o armazenamento seguro.");}}
 async function refreshServiceStatus(){try{const next=await window.aige?.getOrchestratorStatus();if(next)setService(next);}catch{setService({running:false,managed:false,message:"Não foi possível consultar o Orchestrator."});}}
 async function startService(workspaceRoot?:string){setServiceBusy(true);try{const next=await window.aige?.startOrchestrator(workspaceRoot);if(!next)throw new Error("API desktop indisponível.");setService(next);setStatus(next.message);}catch(error){setStatus(error instanceof Error?error.message:"Falha ao iniciar o Orchestrator.");}finally{setServiceBusy(false);}}
 async function stopService(){setServiceBusy(true);try{const next=await window.aige?.stopOrchestrator();if(!next)throw new Error("API desktop indisponível.");setService(next);setStatus(next.message);}catch(error){setStatus(error instanceof Error?error.message:"Falha ao encerrar o Orchestrator.");}finally{setServiceBusy(false);}}
 async function startRuntime(project:Project|null=activeProject,taskId?:string){setRuntimeBusy(true);try{const next=await window.aige?.startRuntime(project?.configPath,taskId);if(!next)throw new Error("API desktop indisponível.");setRuntimeMessage(next.alreadyRunning&&taskId?"O Editor já está aberto. Feche-o e tente novamente para carregar o plano pendente.":next.message);}catch(error){setRuntimeMessage(error instanceof Error?error.message:"Falha ao iniciar o Editor nativo.");}finally{setRuntimeBusy(false);}}
 async function saveKey(provider:Provider){setBusy(provider);setNotice("");try{const next=await window.aige?.saveAiKey(provider,drafts[provider]);if(!next)throw new Error("API desktop indisponível.");setKeys(next);setDrafts(current=>({...current,[provider]:""}));setNotice(`Chave de ${providerNames[provider]} salva com proteção do Windows.`);}catch(error){setNotice(error instanceof Error?error.message:"Falha ao salvar a chave.");}finally{setBusy(null);}}
 async function removeKey(provider:Provider){setBusy(provider);setNotice("");try{const next=await window.aige?.removeAiKey(provider);if(!next)throw new Error("API desktop indisponível.");setKeys(next);setDrafts(current=>({...current,[provider]:""}));setNotice(`Chave de ${providerNames[provider]} removida.`);}catch(error){setNotice(error instanceof Error?error.message:"Falha ao remover a chave.");}finally{setBusy(null);}}
 async function testKey(provider:Provider){setBusy(provider);setNotice("");try{const result=await window.aige?.testAiKey(provider);if(!result)throw new Error("API desktop indisponível.");setNotice(result.message);}catch(error){setNotice(error instanceof Error?error.message:"Falha ao testar a conexão.");}finally{setBusy(null);}}
 function workspaceForProject(project:Project){return project.workspaceRoot;}
 async function requestOrchestrator(route:string,body:Record<string,unknown>){const result=await window.aige?.orchestratorRequest(route,body);if(!result)throw new Error("Ponte segura do Orchestrator indisponível.");if(!result.ok){const detail=result.data?.detail;throw new Error(typeof detail==="string"?detail:JSON.stringify(detail||result.data));}return result.data;}
 async function submit(){
  if(!prompt.trim()||!activeProject||aiBusy)return;
  if(aiProvider==="openai"&&!keys.openai){setStatus("Configure uma chave OpenAI nas Configurações antes de gerar.");return;}
  if(aiProvider==="gemini"&&!keys.gemini){setStatus("Configure uma chave Gemini nas Configurações antes de gerar.");return;}
  setAiBusy(true);setPendingTaskId("");setPendingActions([]);setStatus("Iniciando Orchestrator para a pasta do projeto…");
  try{
   const ready=await window.aige?.startOrchestrator(workspaceForProject(activeProject));
   if(!ready?.running||ready.workspaceConfigured===false){setService(ready||{running:false,managed:false,message:"Launcher indisponível."});setStatus(ready?.message||"Não foi possível iniciar o Orchestrator.");return;}
   setService(ready);
   const task=await requestOrchestrator("/api/tasks",{project:activeProject.name,project_root:activeProject.root,instruction:prompt});
   if(typeof task.task_id!=="string"||!task.task_id)throw new Error("O Orchestrator não retornou o identificador da tarefa.");
   setStatus("Tarefa criada. Gerando plano com "+aiProvider+"…");
   const result=await requestOrchestrator(`/api/tasks/${encodeURIComponent(task.task_id)}/generate-plan`,{provider:aiProvider});
   const actions=Array.isArray(result.plan)?result.plan:[];
   setPendingTaskId(task.task_id);setPendingActions(actions);
   setStatus(`Plano gerado com ${actions.length} ações. Abra o Editor para revisar e aprovar.`);
  }catch(error){setStatus(error instanceof Error?error.message:"Não foi possível gerar o plano.");}
  finally{setAiBusy(false);}
 }
 async function openPlanInEditor(){if(!pendingTaskId||!activeProject)return;await startRuntime(activeProject,pendingTaskId);}

 function providerCard(provider:Provider){const saved=keys[provider];const name=providerNames[provider];return <article className="provider-card" key={provider}><div className="provider-head"><div><b>{name}</b><small>{provider==="openai"?"Modelos OpenAI para planejamento e assistência":"Modelos Gemini para criação e planejamento"}</small></div><span className={saved?"key-state ready":"key-state"}>{saved?"CHAVE SALVA":"NÃO CONFIGURADA"}</span></div><label htmlFor={`key-${provider}`}>CHAVE API</label><div className="key-input"><input id={`key-${provider}`} type={visible[provider]?"text":"password"} autoComplete="new-password" spellCheck={false} value={drafts[provider]} onChange={event=>setDrafts(current=>({...current,[provider]:event.target.value}))} placeholder={saved?"Chave salva. Digite para substituir.":"Cole sua chave API aqui"}/><button className="icon-button" type="button" aria-label={visible[provider]?"Ocultar chave":"Mostrar chave"} onClick={()=>setVisible(current=>({...current,[provider]:!current[provider]}))}>{visible[provider]?<EyeOff/>:<Eye/>}</button></div><div className="provider-actions"><button className="primary-action" disabled={busy!==null||drafts[provider].trim().length<8} onClick={()=>void saveKey(provider)}>{busy===provider?"Aguarde…":"Salvar chave"}</button><button className="secondary-action" disabled={busy!==null||!saved} onClick={()=>void testKey(provider)}><Wifi/> Testar conexão</button><button className="danger-action" disabled={busy!==null||!saved} onClick={()=>void removeKey(provider)}><Trash2/> Remover</button></div></article>;}

 return <main className="shell">
  <header className="top"><div className="brand"><img className="brand-mark" src="/assets/aige-icon.svg" alt="" /><div><b>AIGE</b><small>AI GAME ENGINE <i>·</i> 0.2</small></div></div><div className="top-meta"><span className="system-dot"/><span>AMBIENTE LOCAL</span><span className="top-divider"/><span className="version">DESKTOP PREVIEW</span></div></header>
  <div className="body"><aside className="sidebar"><div className="nav-section"><p>ESPAÇO DE TRABALHO</p><button className={page==="workspace"?"nav-item selected":"nav-item"} onClick={()=>setPage("workspace")}><LayoutDashboard/> Visão geral</button><button className={page==="workspace"?"nav-item":"nav-item"} onClick={()=>setPage("workspace")}><FolderOpen/> Projetos</button></div><div className="sidebar-bottom"><div className="sidebar-status"><span className={service.running?"system-dot":"system-dot offline"}/><div><b>Orchestrator</b><small>{service.running?"Serviço conectado":"Serviço desligado"}</small></div></div><button className={page==="settings"?"nav-item selected":"nav-item"} onClick={()=>{setPage("settings");void refreshKeyStatus();}}><Settings/> Configurações</button></div></aside>
   {page==="settings"?<section className="content settings-page"><div className="page-heading"><div><span className="eyebrow">PREFERÊNCIAS DO APLICATIVO</span><h1>Inteligência artificial</h1><p>Conecte os provedores que vão ajudar a construir seus jogos.</p></div></div><div className="settings-content"><div className="settings-note"><KeyRound/><div><b>Suas chaves ficam protegidas neste computador</b><p>O AIGE usa a proteção de credenciais do Windows. As chaves não são enviadas ao GitHub, nem exibidas novamente depois de salvas.</p></div></div>{!keys.encryptionAvailable&&<div className="warning-note"><CircleAlert/> A proteção segura do sistema não está disponível. O AIGE não salvará chaves em texto puro.</div>}{providerCard("openai")}{providerCard("gemini")}<article className="provider-card local-provider"><div className="provider-head"><div><b>Ollama local</b><small>Execute modelos locais sem chave API.</small></div><span className="key-state">MODELO LOCAL</span></div><p>Não precisa de chave API. O Launcher usa o endereço local padrão do Ollama (127.0.0.1:11434) e o modelo llama3.1:8b. Inicie o Ollama antes de gerar.</p></article>{notice&&<div className="notice" role="status"><CheckCircle2/>{notice}</div>}</div><footer><span>AIGE DESKTOP</span><span>SUAS CREDENCIAIS PERMANECEM LOCAIS</span></footer></section>:<section className="content workspace-page">
    <div className="page-heading workspace-heading"><div><span className="eyebrow">SEU ESPAÇO DE CRIAÇÃO</span><h1>Bem-vindo à AIGE.</h1><p>Transforme ideias em mundos jogáveis.</p></div><button className="run" disabled={runtimeBusy} onClick={()=>void startRuntime(activeProject,pendingTaskId||undefined)}><Play/>{runtimeBusy?"Iniciando…":"Abrir Editor 3D"}<ArrowUpRight/></button></div>
    <section className="project-hero"><div className="hero-copy"><span className="hero-kicker"><span className="hero-pulse"/> PROJETO EM FOCO</span><h2>{activeProject?activeProject.name:"Seu próximo mundo começa aqui."}</h2><p>{activeProject?activeProject.root:projectMessage}</p><div className="hero-actions"><button className="primary-action" disabled={!activeProject||runtimeBusy} onClick={()=>void startRuntime(activeProject,pendingTaskId||undefined)}><Play/> Continuar projeto</button><button className="secondary-action" disabled={projectBusy} onClick={()=>void createProject()}><Plus/> Novo projeto</button></div></div><div className="hero-art" aria-hidden="true"><div className="orbit orbit-one"/><div className="orbit orbit-two"/><div className="hero-cube"><Box/></div><span className="art-star star-a">✦</span><span className="art-star star-b">✧</span></div></section>
    <div className="workspace-grid"><section className="panel projects-panel"><div className="section-heading"><div><span className="eyebrow">BIBLIOTECA</span><h3>Seus projetos</h3></div><button className="text-action" onClick={()=>void openProject()} disabled={projectBusy}>Abrir projeto <ChevronRight/></button></div>{projects.length? <div className="project-list">{projects.map((item,index)=><button key={item.configPath} className={activeProject?.configPath===item.configPath?"project-row active":"project-row"} onClick={()=>setActiveProject(item)}><span className="project-icon"><Box/></span><span className="project-info"><b>{item.name}</b><small>{item.root}</small></span><span className="project-index">{String(index+1).padStart(2,"0")}</span><ChevronRight className="project-chevron"/></button>)}</div>:<div className="empty-projects"><span className="empty-icon"><FolderPlus/></span><b>Nenhum projeto por aqui ainda</b><p>Crie um projeto novo ou importe uma pasta AIGE existente para começar.</p><div><button className="primary-action" disabled={projectBusy} onClick={()=>void createProject()}><Plus/> Criar projeto</button><button className="secondary-action" disabled={projectBusy} onClick={()=>void openProject()}><FolderOpen/> Importar projeto</button></div></div>}</section>
     <section className="panel ai-panel"><div className="section-heading"><div><span className="eyebrow">ASSISTENTE DE CRIAÇÃO</span><h3>AI Creator</h3></div><span className="ai-spark"><Sparkles/></span></div><p className="ai-intro">Descreva o que você quer criar. A AIGE gera um plano para revisão antes de qualquer alteração no projeto.</p><label className="prompt-label" htmlFor="ai-provider">PROVEDOR DE IA</label><select id="ai-provider" className="ai-provider-select" value={aiProvider} onChange={e=>void changeAiProvider(e.target.value as AiProvider)}><option value="ollama">Ollama local · llama3.1:8b</option><option value="gemini" disabled={!keys.gemini}>Google Gemini{keys.gemini?"":" · configure a chave"}</option><option value="openai" disabled={!keys.openai}>OpenAI{keys.openai?"":" · configure a chave"}</option></select>{aiProvider==="ollama"&&<div className="ollama-check-row"><button className="provider-check" type="button" disabled={ollamaChecking} onClick={()=>void testOllama()}>{ollamaChecking?"Verificando…":"Testar Ollama local"}</button>{ollamaCheck&&<span className={ollamaCheck.ok?"ollama-check-ok":"ollama-check-error"}>{ollamaCheck.message}</span>}</div>}<div className="provider-summary"><div className="provider-mini"><span className="provider-symbol openai-symbol">O</span><div><b>OpenAI</b><small>{keys.openai?"Chave configurada":"Não configurado"}</small></div><span className={keys.openai?"mini-dot ready":"mini-dot"}/></div><div className="provider-mini"><span className="provider-symbol gemini-symbol">✦</span><div><b>Gemini</b><small>{keys.gemini?"Chave configurada":"Não configurado"}</small></div><span className={keys.gemini?"mini-dot ready":"mini-dot"}/></div></div><label className="prompt-label" htmlFor="creator-prompt">SUA INSTRUÇÃO</label><textarea id="creator-prompt" value={prompt} onChange={e=>setPrompt(e.target.value)} placeholder="Ex.: Crie uma cena de floresta com terreno, árvores e iluminação ao entardecer…"/><button className="send" disabled={!prompt.trim()||!activeProject||aiBusy} onClick={()=>void submit()}><Sparkles/> {aiBusy?"Processando…":"Gerar plano com IA"}</button>{pendingTaskId&&<div className="generated-plan"><div className="plan-heading"><b>Plano de criação</b><span>{pendingActions.length} ações</span></div><div className="plan-action-list">{pendingActions.slice(0,8).map((action,index)=><div className="plan-action" key={`${action.type}-${index}`}><span>{String(index+1).padStart(2,"0")}</span><div><b>{action.type.replace(/_/g," ")}</b><small>{action.name||action.entity_id||action.script_path||"Ação da cena"}</small></div></div>)}</div>{pendingActions.length>8&&<small className="plan-more">+ {pendingActions.length-8} ações adicionais</small>}<button className="primary-action approve-plan" disabled={runtimeBusy||!activeProject} onClick={()=>void openPlanInEditor()}>Revisar e aprovar no Editor 3D</button></div>}<div className="ai-feedback" role="status"><span className={service.running?"mini-dot ready":"mini-dot"}/>{status}</div></section>
    </div>
    <div className="workspace-footer"><span><Cpu/> C++20 <i/> LUA 5.4 <i/> SDL3</span><span><Clock3/> {runtimeMessage}</span></div>
   </section>}
  </div>
 </main>;
}
