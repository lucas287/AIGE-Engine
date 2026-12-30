import { useEffect, useState } from "react";
import { Bot, Box, Code2, FolderOpen, Play, Settings, Sparkles, Terminal, Eye, EyeOff, KeyRound, CheckCircle2, CircleAlert, Trash2, Wifi, Square } from "lucide-react";

type Provider = "openai" | "gemini";
type KeyStatus = { openai: boolean; gemini: boolean; encryptionAvailable: boolean };
type ServiceStatus = { running: boolean; managed: boolean; message: string };\ntype Project = { name: string; root: string; configPath: string; defaultScene: string };
const providerNames: Record<Provider, string> = { openai: "OpenAI", gemini: "Google Gemini" };

export default function App() {
 const [prompt,setPrompt]=useState("");
 const [status,setStatus]=useState("AIGE v0.2 · Núcleo em construção");
 const [page,setPage]=useState<"workspace"|"settings">("workspace");
 const [keys,setKeys]=useState<KeyStatus>({openai:false,gemini:false,encryptionAvailable:false});
 const [drafts,setDrafts]=useState<Record<Provider,string>>({openai:"",gemini:""});
 const [visible,setVisible]=useState<Record<Provider,boolean>>({openai:false,gemini:false});
 const [busy,setBusy]=useState<Provider|null>(null);
 const [notice,setNotice]=useState("");
 const [service,setService]=useState<ServiceStatus>({running:false,managed:false,message:"Orchestrator ainda não iniciado."});
 const [serviceBusy,setServiceBusy]=useState(false);
 const [runtimeMessage,setRuntimeMessage]=useState("Editor nativo pronto para iniciar.");
 const [runtimeBusy,setRuntimeBusy]=useState(false);\n const [projects,setProjects]=useState<Project[]>([]);\n const [activeProject,setActiveProject]=useState<Project|null>(null);\n const [projectBusy,setProjectBusy]=useState(false);\n const [projectMessage,setProjectMessage]=useState("Crie ou abra um projeto AIGE para começar.");

 useEffect(()=>{ void refreshKeyStatus(); void refreshServiceStatus(); void refreshProjects(); },[]);\n async function refreshProjects(){try{const items=await window.aige?.listProjects();if(items){setProjects(items);if(!activeProject&&items.length)setActiveProject(items[0]);}}catch{setProjectMessage("Não foi possível carregar os projetos recentes.");}}\n async function openProject(){setProjectBusy(true);try{const next=await window.aige?.openProject();if(next&&!next.canceled&&next.root){setActiveProject(next as Project);setProjectMessage("Projeto aberto no Launcher.");await refreshProjects();}}catch(error){setProjectMessage(error instanceof Error?error.message:"Falha ao abrir projeto.");}finally{setProjectBusy(false);}}\n async function createProject(){setProjectBusy(true);try{const location=await window.aige?.chooseProjectCreateLocation();if(!location||location.canceled||!location.parentDirectory)return;const name=window.prompt("Nome do novo projeto AIGE:","MeuJogo");if(!name)return;const next=await window.aige?.createProject(location.parentDirectory,name);if(next){setActiveProject(next);setProjectMessage("Projeto criado e selecionado.");await refreshProjects();}}catch(error){setProjectMessage(error instanceof Error?error.message:"Falha ao criar projeto.");}finally{setProjectBusy(false);}}
 async function refreshKeyStatus(){
  if(!window.aige){setNotice("Configuração segura disponível somente no aplicativo desktop.");return;}
  try{setKeys(await window.aige.getAiKeyStatus());}
  catch{setNotice("Não foi possível consultar o armazenamento seguro.");}
 }
 async function refreshServiceStatus(){
  try{const next=await window.aige?.getOrchestratorStatus();if(next)setService(next);}
  catch{setService({running:false,managed:false,message:"Não foi possível consultar o Orchestrator."});}
 }
 async function startService(){
  setServiceBusy(true);
  try{const next=await window.aige?.startOrchestrator();if(!next)throw new Error("API desktop indisponível.");setService(next);setStatus(next.message);}
  catch(error){setStatus(error instanceof Error?error.message:"Falha ao iniciar o Orchestrator.");}
  finally{setServiceBusy(false);}
 }
 async function stopService(){
  setServiceBusy(true);
  try{const next=await window.aige?.stopOrchestrator();if(!next)throw new Error("API desktop indisponível.");setService(next);setStatus(next.message);}
  catch(error){setStatus(error instanceof Error?error.message:"Falha ao encerrar o Orchestrator.");}
  finally{setServiceBusy(false);}
 }
 async function startRuntime(){
  setRuntimeBusy(true);
  try{const next=await window.aige?.startRuntime();if(!next)throw new Error("API desktop indisponível.");setRuntimeMessage(next.message);}
  catch(error){setRuntimeMessage(error instanceof Error?error.message:"Falha ao iniciar o Editor nativo.");}
  finally{setRuntimeBusy(false);}
 }
 async function saveKey(provider:Provider){
  setBusy(provider);setNotice("");
  try{const next=await window.aige?.saveAiKey(provider,drafts[provider]);if(!next)throw new Error("API desktop indisponível.");setKeys(next);setDrafts(current=>({...current,[provider]:""}));setNotice(`Chave de ${providerNames[provider]} salva com proteção do Windows.`);}
  catch(error){setNotice(error instanceof Error?error.message:"Falha ao salvar a chave.");}
  finally{setBusy(null);}
 }
 async function removeKey(provider:Provider){
  setBusy(provider);setNotice("");
  try{const next=await window.aige?.removeAiKey(provider);if(!next)throw new Error("API desktop indisponível.");setKeys(next);setDrafts(current=>({...current,[provider]:""}));setNotice(`Chave de ${providerNames[provider]} removida.`);}
  catch(error){setNotice(error instanceof Error?error.message:"Falha ao remover a chave.");}
  finally{setBusy(null);}
 }
 async function testKey(provider:Provider){
  setBusy(provider);setNotice("");
  try{const result=await window.aige?.testAiKey(provider);if(!result)throw new Error("API desktop indisponível.");setNotice(result.message);}
  catch(error){setNotice(error instanceof Error?error.message:"Falha ao testar a conexão.");}
  finally{setBusy(null);}
 }
 async function submit(){
  if(!prompt.trim())return;
  setStatus("Verificando Orchestrator…");
  try{
   const ready=await window.aige?.startOrchestrator();
   if(!ready?.running){setService(ready||{running:false,managed:false,message:"Launcher indisponível."});setStatus(ready?.message||"Não foi possível iniciar o Orchestrator.");return;}
   setService(ready);
   if(!activeProject)throw new Error("Crie ou abra um projeto antes de enviar tarefas para a IA.");\n   const response=await fetch("http://127.0.0.1:8765/api/tasks",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({project:activeProject.name,project_root:activeProject.root,instruction:prompt})});
   if(!response.ok)throw new Error(`Orchestrator respondeu com HTTP ${response.status}.`);
   const data=await response.json();setStatus(data.message||data.status||"Tarefa enviada.");
  }catch(error){setStatus(error instanceof Error?error.message:"Não foi possível enviar a tarefa.");}
 }
 function providerCard(provider:Provider){
  const saved=keys[provider];const name=providerNames[provider];
  return <article className="provider-card" key={provider}>
   <div className="provider-head"><div><b>{name}</b><small>{provider==="openai"?"Modelos OpenAI para planejamento e assistência":"Modelos Gemini para criação e planejamento"}</small></div><span className={saved?"key-state ready":"key-state"}>{saved?"CHAVE SALVA":"NÃO CONFIGURADA"}</span></div>
   <label htmlFor={`key-${provider}`}>CHAVE API</label>
   <div className="key-input"><input id={`key-${provider}`} type={visible[provider]?"text":"password"} autoComplete="new-password" spellCheck={false} value={drafts[provider]} onChange={event=>setDrafts(current=>({...current,[provider]:event.target.value}))} placeholder={saved?"Chave salva. Digite para substituir.":"Cole sua chave API aqui"} /><button className="icon-button" type="button" aria-label={visible[provider]?"Ocultar chave":"Mostrar chave"} onClick={()=>setVisible(current=>({...current,[provider]:!current[provider]}))}>{visible[provider]?<EyeOff/>:<Eye/>}</button></div>
   <div className="provider-actions"><button className="primary-action" disabled={busy!==null||drafts[provider].trim().length<8} onClick={()=>void saveKey(provider)}>{busy===provider?"Aguarde…":"Salvar chave"}</button><button className="secondary-action" disabled={busy!==null||!saved} onClick={()=>void testKey(provider)}><Wifi/> Testar conexão</button><button className="danger-action" disabled={busy!==null||!saved} onClick={()=>void removeKey(provider)}><Trash2/> Remover</button></div>
  </article>;
 }
 return <main className="shell">
  <header className="top"><div className="brand"><span className="logo"><Box/></span><div><b>AIGE</b><small>AI GAME ENGINE · v0.2</small></div></div><span className="local">● LOCAL WORKSPACE</span></header>
  <div className="body"><aside><p>WORKSPACE</p><button className={page==="workspace"?"nav-item selected":"nav-item"} onClick={()=>setPage("workspace")}><FolderOpen/> Projetos</button><button className="nav-item disabled" disabled><Box/> Cena 3D</button><button className="nav-item disabled" disabled><Code2/> Scripts Lua</button><button className="nav-item disabled" disabled><Terminal/> Console</button><button className={page==="settings"?"nav-item selected settings":"nav-item settings"} onClick={()=>{setPage("settings");void refreshKeyStatus();}}><Settings/> Configurações</button></aside>
   {page==="settings"?<section className="content settings-page"><div className="intro"><div><label>CONFIGURAÇÕES DO APLICATIVO</label><h1>Inteligência Artificial</h1><p>Gerencie suas conexões com os provedores de IA.</p></div></div>
    <div className="settings-content"><div className="settings-note"><KeyRound/><div><b>Suas chaves ficam protegidas neste computador</b><p>O AIGE usa a proteção de credenciais do Windows. As chaves não são enviadas ao GitHub, nem exibidas novamente depois de salvas.</p></div></div>
     {!keys.encryptionAvailable&&<div className="warning-note"><CircleAlert/> A proteção segura do sistema não está disponível. O AIGE não salvará chaves em texto puro.</div>}
     {providerCard("openai")}{providerCard("gemini")}
     <article className="provider-card local-provider"><div className="provider-head"><div><b>Ollama local</b><small>Execute modelos locais sem chave API.</small></div><span className="key-state">CONFIGURAÇÃO LOCAL</span></div><p>O Launcher poderá detectar o Ollama e os modelos instalados. Nenhuma chave é necessária.</p></article>
     {notice&&<div className="notice" role="status"><CheckCircle2/>{notice}</div>}
    </div>
    <footer><span>● AIGE LOCAL</span><span>CHAVES PROTEGIDAS PELO WINDOWS</span></footer>
   </section>:<section className="content"><div className="intro"><div><label>ESTÚDIO DE DESENVOLVIMENTO</label><h1>Vamos construir mundos.</h1><p>Uma engine independente. Duas IAs. Um fluxo de desenvolvimento.</p></div><button className="run" disabled={runtimeBusy} onClick={()=>void startRuntime()}><Play/> {runtimeBusy?"Iniciando…":"Executar Editor"}</button></div>
    <section className="project-manager"><div className="project-manager-head"><div><b>Projeto atual</b><small>{activeProject?activeProject.root:projectMessage}</small></div><div className="project-actions"><button className="secondary-action" disabled={projectBusy} onClick={()=>void openProject()}><FolderOpen/> Abrir / Importar</button><button className="primary-action" disabled={projectBusy} onClick={()=>void createProject()}>＋ Novo projeto</button></div></div>{projects.length>0&&<div className="recent-projects"><label>PROJETOS RECENTES</label>{projects.map(item=><button key={item.configPath} className={activeProject?.configPath===item.configPath?"recent-project active":"recent-project"} onClick={()=>setActiveProject(item)}><b>{item.name}</b><small>{item.root}</small></button>)}</div>}</section>\n    <div className="panels"><div className="viewport"><div className="bar"> <span>◈ GAME VIEWPORT</span><span>OPENGL · 3D</span></div><div className="scene"><div className="cube"><Box size={48}/></div><h2>Viewport da AIGE</h2><p>{activeProject?`Projeto selecionado: ${activeProject.name}`:"Crie ou abra um projeto para começar."}</p><small>C++20 · SDL3 · OPENGL 3.3</small></div></div>
    <div className="ai"><h3><Sparkles/> AI CONTROL CENTER</h3><div className="agent"><span className="bubble"><Bot/></span><div><b>OpenAI</b><small>{keys.openai?"Chave configurada":"Configure em Configurações"}</small></div><em>{keys.openai?"CONFIGURADO":"PENDENTE"}</em></div><div className="agent"><span className="bubble claude">G</span><div><b>Google Gemini</b><small>{keys.gemini?"Chave configurada":"Configure em Configurações"}</small></div><em>{keys.gemini?"CONFIGURADO":"PENDENTE"}</em></div>
     <div className="status"><b>EDITOR NATIVO</b><p>{runtimeMessage}</p><b>ORCHESTRATOR · {service.running?"ONLINE":"OFFLINE"}</b><p>{service.message}</p><div className="provider-actions"><button className="primary-action" disabled={serviceBusy||service.running} onClick={()=>void startService()}><Play/> Iniciar serviço</button><button className="secondary-action" disabled={serviceBusy||!service.running||!service.managed} onClick={()=>void stopService()}><Square/> Encerrar</button></div></div>
     <label>DESCREVA SUA IDEIA</label><textarea value={prompt} onChange={e=>setPrompt(e.target.value)} placeholder="Ex.: Crie uma cena 3D com um personagem em terceira pessoa..."/><button className="send" disabled={!prompt.trim()||!activeProject} onClick={()=>void submit()}><Sparkles/> Enviar tarefa</button></div></div>
    <footer><span>● AIGE LOCAL</span><span>C++20 · LUA 5.4 · PYTHON · REACT</span></footer>
   </section>}
  </div>
 </main>;
}
