# AIGE Orchestrator

O Orchestrator é o serviço local de IA da AIGE. Ele lê contexto limitado do projeto, transforma instruções em planos de ações para o editor e exige aprovação humana explícita antes de entregar qualquer alteração ao editor.

## Tecnologias

- Engine: C++20, SDL3, OpenGL e Dear ImGui.
- Scripting: Lua 5.4 compilado a partir dos fontes incluídos no projeto.
- Orchestrator: Python 3.10+, FastAPI e Pydantic.
- Provedores de planejamento: `mock` para testes locais e `openai` para planos gerados por IA.

## Requisitos

- AIGE compilada e em execução no mesmo computador.
- Python 3.10 ou superior.
- Uma chave OpenAI somente se for usar o provedor `openai`; o provedor `mock` funciona sem chave.

## Configurar o workspace

O serviço e o editor precisam acessar os mesmos arquivos de projeto na mesma máquina.

1. Copie `.env.example` para `.env`.
2. Configure `AIGE_WORKSPACE` com o caminho absoluto da pasta que contém seus projetos AIGE. Exemplo: se o projeto estiver em `C:\\AIGEProjects\\MeuJogo`, configure `AIGE_WORKSPACE=C:\\AIGEProjects`.
3. Se usar OpenAI, configure `OPENAI_API_KEY` no arquivo `.env`. Nunca envie esse arquivo ao GitHub nem compartilhe a chave.
4. Abra no editor AIGE o mesmo projeto que está dentro do workspace.

## Iniciar no Windows

Dentro da pasta `orchestrator`, execute:

```powershell
py -m venv .venv
.venv\\Scripts\\Activate.ps1
py -m pip install -r requirements.txt
Copy-Item .env.example .env
# Edite .env e configure AIGE_WORKSPACE (e OPENAI_API_KEY, se necessário)
py -m uvicorn app.main:app --host 127.0.0.1 --port 8765
```

O serviço escuta somente em `127.0.0.1` por padrão. Verifique `http://127.0.0.1:8765/health`.

## Fluxo seguro de criação

1. Crie ou abra um projeto no editor AIGE e configure o workspace para apontar para a pasta que contém esse projeto.
2. Crie uma tarefa com `POST /api/tasks`, informando o nome da pasta do projeto e a instrução.
3. Gere uma proposta com `POST /api/tasks/{task_id}/generate-plan`. Use o provedor `mock` para o primeiro teste.
4. Revise as ações retornadas. A proposta ainda não altera a cena nem executa arquivos.
5. Aprove explicitamente com `POST /api/tasks/{task_id}/approve` e o corpo `{"confirm": true}`.
6. Mantenha o editor aberto com o projeto carregado e fora do Play Mode. O editor recebe o plano aprovado pelo arquivo local de integração.
7. Consulte `GET /api/tasks/{task_id}`. Quando o editor grava um recibo correspondente, a tarefa passa de `approved` para `applied`.

## Ações atualmente suportadas pelo bridge do editor

- `create_entity`: cria uma entidade com nome definido.
- `set_transform`: altera posição, rotação e escala de uma entidade existente.
- `set_mesh`: associa um modelo OBJ existente em caminho relativo dentro do projeto.
- `set_material`: configura cor base, rugosidade e metalicidade.
- `set_physics`: configura dimensões da colisão, massa, restituição, gravidade e estado estático.
- `set_camera`: configura campo de visão, planos de corte e câmera principal.
- `set_directional_light`: configura cor e intensidade da luz direcional.
- `attach_lua_script`: associa um script Lua existente em `Assets`.
- `create_lua_script`: cria um novo script Lua em `Assets` somente após aprovação e depois o associa à entidade.

O identificador de entidade usado nas ações é atualmente o nome exato da entidade, não um ID numérico. Os valores de rotação são em radianos. Os caminhos de modelos e scripts são relativos e validados; caminhos absolutos, travessia com `..` e links simbólicos que escapem do projeto são rejeitados.

`create_scene` ainda é metadado de planejamento: não cria uma cena nova no editor. O bridge aplica apenas as ações listadas acima.

## Painel de IA e Desktop Shell

O painel nativo `Criar com IA` do editor conversa com o Orchestrator, apresenta o plano e exige aprovação explícita antes da aplicação. Depois, acompanha o recibo escrito pelo editor para confirmar a conclusão. Ao gerar um plano, o editor também envia um snapshot somente de leitura da cena que está na memória, incluindo alterações ainda não salvas. O snapshot é limitado a 200 entidades e 48 KB; quando presente, ele tem prioridade sobre a cena salva para evitar que a IA planeje usando um estado desatualizado. O snapshot não grava nem altera a cena.

O Desktop Shell React/Electron é uma interface inicial separada: verifica a conexão com o serviço, lista projetos e registra tarefas. Ele ainda não substitui o editor nativo nem representa um editor 3D completo. A área de viewport demonstrativa não deve ser confundida com uma cena 3D efetivamente renderizada.

## Contexto e segurança

- O contexto enviado ao provedor é limitado a 30 arquivos, 16 KB por arquivo e 64 KB no total.
- A coleta prioriza cenas, manifestos, scripts e arquivos de configuração.
- Pastas de build, dependências, caches e ambientes virtuais são ignorados.
- Credenciais comuns são removidas do texto antes do envio ao provedor.
- Os planos passam por validação de tipos, limites numéricos e caminhos seguros.
- As ações aprovadas são registradas em um log de auditoria.
- Scripts gerados têm limite de 16 KB e não podem sobrescrever arquivos existentes.
- Não existe execução arbitrária de shell ou terminal.
- O serviço não deve ser exposto diretamente à internet.

## O que ainda não está implementado

- Edição irrestrita de arquivos ou criação de arquivos arbitrários pela IA (o fluxo atual é limitado a arquivos existentes e extensões permitidas).
- Leitura automática de logs de falha e diagnóstico autônomo; os diagnósticos estruturados e a análise manual já estão disponíveis.
- Ciclo autônomo de correção, recompilação e validação.
- Criação completa de cenas, terrenos, níveis e jogos inteiros por linguagem natural.
- Editor Desktop totalmente integrado ao núcleo nativo.
- Serviço online ou colaboração multiplayer.

Esses recursos fazem parte da evolução planejada da AIGE, mas não devem ser considerados disponíveis até serem implementados e testados.


## Human-approved file patches

The Orchestrator now supports bounded text-file patch proposals:

1. Submit a project-relative path and proposed replacement content to
   `POST /api/projects/{project}/patch-proposals`.
2. Review the returned unified diff and proposal metadata. Creating a proposal
   does not modify the project.
3. Apply only after an explicit `{"confirm": true}` request to
   `POST /api/patch-proposals/{proposal_id}/approve`.
4. Approval rechecks the original SHA-256. If the file changed since proposal
   creation, the operation returns a conflict and does not overwrite it.
5. Successful application uses a temporary file and atomic replacement, and
   retains the original under `.aige/ai/backups/`.

Initial scope is deliberately narrow: existing UTF-8 text files with approved
source/documentation/scene extensions, up to 256 KB. Absolute paths, traversal,
symlink targets, generated/build folders, binary files, and new-file creation
are rejected. There is no arbitrary shell execution or autonomous approval.
Automatic failure repair remains future work.

## Human-approved build and test execution

The Orchestrator can preview and, after explicit human confirmation, run only
these fixed operations against an already-configured project build directory:

1. `GET /api/projects/{project}/build-preview` validates
   `engine/CMakeLists.txt`, `engine/build/CMakeCache.txt`, the configured
   CMake source directory, and the availability of CMake/CTest. It does not
   start a process or modify files.
2. Review the exact Release build and CTest steps returned by the preview.
3. Submit `POST /api/projects/{project}/build` with
   `{"confirm": true}` to approve and execute those two fixed commands.
4. CTest runs only if the build succeeds. The response includes each exit code,
   duration, status, and bounded output.

The runner does not accept command strings, shell scripts, custom arguments,
package installation, or arbitrary executables. It uses argument arrays with
`shell=False`, requires an existing configured build directory whose CMake
cache points to that project's `engine` directory, rejects symlinked build
paths, applies a 180-second build timeout and a 90-second test timeout, and
limits returned logs to 64 KB per step. A timed-out process is terminated.
The build itself can execute build rules already defined by the project, so
only approve builds for source trees you trust. Configure the build manually
in a trusted local environment before using this endpoint.

This is not autonomous repair: the Orchestrator does not edit code in response
to a failed build, retry, install dependencies, or publish binaries.


## Structured build diagnostics

Each approved build/test result now includes a bounded `diagnostics` list per
step. The parser recognizes common MSVC, GCC/Clang, CMake, and CTest failure
formats and extracts severity, source location, code, and message where
available. Unrecognized output remains available in the bounded raw log; it is
not guessed into an error. Diagnostics are analysis data only: the Orchestrator
does not edit source files or automatically retry. A proposed correction must
go through the existing human-reviewed patch workflow, followed by a separate
explicit build approval.


## AI-assisted build failure analysis

After a build returns structured diagnostics, the client may submit them to
`POST /api/build-diagnostics/analyze` with provider `mock` or `openai`.
The endpoint validates and bounds each diagnostic, then returns a concise
explanation, likely causes, recommended checks, and a confidence level.
The OpenAI provider requires `OPENAI_API_KEY`. Diagnostic text is treated as
untrusted input. This endpoint is read-only: it does not inspect or modify
project files, execute commands, or create a patch. Any later source correction
must be proposed through the existing bounded diff workflow and separately
approved by a human.


## AI-assisted review-only patch proposals

For a selected compiler error and an existing project source file, the client
may call
`POST /api/projects/{project}/build-diagnostics/propose-patch` with:

```json
{
  "path": "src/Player.cpp",
  "provider": "openai",
  "diagnostic": {
    "tool": "msvc",
    "severity": "error",
    "file": "src/Player.cpp",
    "line": 42,
    "column": 7,
    "code": "C2065",
    "message": "undeclared identifier"
  }
}
```

The endpoint reads only the selected existing UTF-8 source file (maximum 64 KB),
rejects unsafe paths and likely credential-bearing files, and asks the selected
provider for a complete replacement proposal. The returned content is passed
to the existing patch-proposal store, which returns a unified diff and proposal
ID. The source file is not changed. The client must display the diff for human
review; applying it requires the separate explicit approval endpoint described
above, and a later build still requires its own approval.

The mock provider intentionally does not invent code fixes. It returns no-change
so that tests can verify the safe rejection path. The OpenAI provider requires
`OPENAI_API_KEY`. Provider output is bounded and validated; it is never
executed. This is a proposal workflow, not an automatic repair loop.
