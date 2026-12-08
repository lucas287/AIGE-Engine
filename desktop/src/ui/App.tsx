import { useState } from "react";
import { Bot, Box, Code2, FolderOpen, Play, Settings, Sparkles, Terminal } from "lucide-react";
export default function App() {
 const [prompt,setPrompt]=useState(""); const [status,setStatus]=useState("AIGE v0.2 · Núcleo em construção");
 async function submit(){
  if(!prompt.trim())return; setStatus("Registrando tarefa…");
  try{const r=await fetch("http://127.0.0.1:8765/api/tasks",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({project:"meu-primeiro-jogo",instruction:prompt})});const d=await r.json();setStatus(d.message||d.status);}
  catch{setStatus("Orquestrador offline. Inicie o serviço Python.");}
 }
 return <main className="shell">
  <header className="top"><div className="brand"><span className="logo"><Box/></span><div><b>AIGE</b><small>AI GAME ENGINE · v0.2</small></div></div><span className="local">● LOCAL WORKSPACE</span></header>
  <div className="body"><aside><p>WORKSPACE</p><button className="selected"><FolderOpen/> Projetos</button><button><Box/> Cena 3D</button><button><Code2/> Scripts Lua</button><button><Terminal/> Console</button><button className="settings"><Settings/> Configurações</button></aside>
   <section className="content"><div className="intro"><div><label>ESTÚDIO DE DESENVOLVIMENTO</label><h1>Vamos construir mundos.</h1><p>Uma engine independente. Duas IAs. Um fluxo de desenvolvimento.</p></div><button className="run" onClick={()=>setStatus("Runtime OpenGL em implementação.")}><Play/> Executar</button></div>
    <div className="panels"><div className="viewport"><div className="bar"> <span>◈ GAME VIEWPORT</span><span>OPENGL · 3D</span></div><div className="scene"><div className="cube"><Box size={48}/></div><h2>Viewport da AIGE</h2><p>Próximo passo: renderizar a primeira malha 3D.</p><small>C++20 · SDL3 · OPENGL 3.3</small></div></div>
    <div className="ai"><h3><Sparkles/> AI CONTROL CENTER</h3><div className="agent"><span className="bubble"><Bot/></span><div><b>ChatGPT</b><small>Planejamento e construção</small></div><em>ADAPTER PENDENTE</em></div><div className="agent"><span className="bubble claude">C</span><div><b>Claude</b><small>Revisão e otimização</small></div><em>ADAPTER PENDENTE</em></div><div className="status"><b>STATUS DO PROJETO</b><p>{status}</p></div><label>DESCREVA SUA IDEIA</label><textarea value={prompt} onChange={e=>setPrompt(e.target.value)} placeholder="Ex.: Crie uma cena 3D com um personagem em terceira pessoa..."/><button className="send" onClick={submit}><Sparkles/> Enviar tarefa</button></div></div>
    <footer><span>● AIGE LOCAL</span><span>C++20 · LUA 5.4 · PYTHON · REACT</span></footer>
   </section>
  </div>
 </main>;
}
