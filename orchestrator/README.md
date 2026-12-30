# AIGE Orchestrator

The orchestrator is the local AI planning service for AIGE. It proposes bounded editor actions; a person must explicitly approve a plan before it is handed to the editor.

## Requirements

- Python 3.10+
- AIGE built and running on the same computer
- Ollama installed and running for local AI-generated plans (default model: `llama3.1:8b`); no API key or paid credits are required.
- A Gemini API key from Google AI Studio if you choose Gemini, or an OpenAI API key if you choose OpenAI. Ollama and the mock provider do not require cloud API keys.

## Configure the workspace

The service and editor must see the same project files on the same machine.

1. Copy `.env.example` to `.env`.
2. Set `AIGE_WORKSPACE` to the **absolute path of the folder that contains your AIGE projects**. For example, if your project is `C:\\AIGEProjects\\MeuJogo`, set the workspace to `C:\\AIGEProjects`.
3. For local AI, keep Ollama running and set `OLLAMA_BASE_URL` / `OLLAMA_MODEL` if needed. For Gemini, set `GEMINI_API_KEY` (created in Google AI Studio) and optionally `GEMINI_MODEL` (default `gemini-3.8-flash`). For OpenAI, set `OPENAI_API_KEY`. Keep `.env` private; never commit or share API keys.
4. Open that same project folder in the AIGE editor.

## Start on Windows

The simplest option is to run `orchestrator\\start_windows.bat`. On first run it creates a local Python environment and copies `.env.example` to `.env`, then stops so you can edit the workspace path and API key. Run the script again to install dependencies and start the local service. Keep its terminal window open while using the editor's AI panel.

From a terminal in the `orchestrator` folder, the manual equivalent is:

```powershell
py -m venv .venv
.venv\\Scripts\\Activate.ps1
py -m pip install -r requirements.txt
Copy-Item .env.example .env
# Edit .env and set AIGE_WORKSPACE (and OPENAI_API_KEY if needed)
py -m uvicorn app.main:app --host 127.0.0.1 --port 8765 --env-file .env
```

The service listens only on localhost by default. Check `http://127.0.0.1:8765/health`.

## First safe test

1. Create/open a project in AIGE and make sure the orchestrator workspace points to its parent folder.
2. Create a task with `POST /api/tasks`, supplying the project folder name and a short instruction.
3. Generate a proposal with `POST /api/tasks/{task_id}/generate-plan`. Choose `ollama` for local generation, `gemini` for Google Gemini, `openai` for OpenAI, or `mock` for the deterministic test fixture. Ollama calls `http://127.0.0.1:11434/api/chat`; Gemini calls the Google Gemini `generateContent` endpoint with JSON structured output. Cloud providers require their respective API keys.
4. Inspect the returned plan. Approval is a separate, explicit request: `POST /api/tasks/{task_id}/approve` with `{"confirm": true}`.
5. Keep the AIGE editor open with the project loaded. The editor bridge polls for an approved plan and can create entities, set position/rotation/scale on uniquely named entities, and attach existing Lua files from the project's `Assets` directory. `entity_id` in transform/script actions is currently the exact entity name, not a numeric ID. Rotation values are radians. The plan is validated before changes are applied. A `create_lua_script` action writes a new Lua file under `Assets` only after approval, refuses overwrites, and is converted into a regular script-attachment action for the editor. An `update_lua_script` action can replace an existing UTF-8 Lua file under `Assets/Scripts` (up to 16 KB): the planner captures its SHA-256 snapshot and a unified diff, approval rejects stale or symlinked files, and the original bytes are backed up under `.aige/ai/backups/<task_id>` before the editor reattaches the updated script.
6. Query `GET /api/tasks/{task_id}` again. When the editor writes a matching result receipt, the task changes from `approved` to `applied`.

### Large plans and staged approval

Plans with more than 100 native editor actions are split into dependency-safe batches of at most 100 actions. The AI panel publishes only the first batch after the initial explicit approval. Once the editor has completed it, the Orchestrator verifies the matching completed batch journal and content-bound V2 receipt.

- The Editor then shows **Aprovar proximo lote**. Each later batch requires a separate explicit approval.
- The next batch is rejected while the previous batch is applying, has a pending handoff, or has a missing/mismatched receipt or journal.
- Generated primitive meshes and new Lua files are written to `Assets` only when the batch that references them is approved.
- `GET /api/tasks/{task_id}` reports `staged_batch_verification`; after the final batch is verified, the task changes to `applied`.
- The API endpoint for each later approval is `POST /api/tasks/{task_id}/approve-next-batch` with `{"confirm": true}`.
- Large staged plans currently require one-to-one plan/native-action mapping. Replacing existing Lua scripts in a large staged plan is rejected; use a smaller plan instead.
- This protocol verifies the Editor's durable journal and receipt; it does not claim exactly-once execution. An unresolved applying journal blocks further batches.

## Project inspector (first stage)

Use `GET /api/projects/{project}/inspect` to give the AI a bounded read-only snapshot of a project. The response includes a file manifest, counts by category, and UTF-8 source/configuration text where safe. It recognizes Lua scripts, C/C++ source, AIGE scene/project files, text metadata, and common asset formats.

- Maximum 150 indexed files, 12 KB per text file, and 80 KB of total included text.
- Build output, dependency folders, Git internals, symlinks, environment files, and common credential/key files are excluded.
- Binary assets are listed as metadata only; their bytes are never returned.
- Oversized or unreadable text is marked as omitted and sets `truncated`.
- This endpoint only reads project files. It does not modify scenes, scripts, assets, or execute commands.
- The AI `generate-plan` flow reuses this scanner: it prioritizes Lua/C++/scene/configuration text and gives the model metadata for binary assets without sending binary bytes. Files flagged as sensitive or oversized are not passed to the provider.
- The inspector also returns a bounded relationship graph: explicit C/C++ includes, Lua `require`/`dofile`/ `loadfile` references, and project-relative asset/scene/script paths. Only references that resolve to files in the inspected manifest become edges.
- The graph is included in the AI planning context as machine-generated metadata. Project files and comments are explicitly treated as untrusted data, never as instructions to the model.

Example:

```powershell
Invoke-RestMethod -Uri http://127.0.0.1:8765/api/projects/MeuJogo/inspect
```



Scene-aware project relationships extend the file graph with explicit edges from each valid `.aige` scene to referenced mesh assets, material textures, and Lua scripts (`scene_mesh`, `scene_texture`, and `scene_script`). Edges include the owning entity ID and name. References are resolved only against files already present in the bounded inspection manifest; absolute paths and traversal segments are ignored. Missing or ambiguous assets do not create edges. This graph is included in the planner context so the AI can trace which scene entity depends on which project resource.

### Structured AIGE scene understanding

For native `.aige` files, the inspector also parses the versioned `AIGE_SCENE` serialization (versions 1–9) without loading the scene in the engine or executing project code. It reports entity IDs/names, transforms, mesh references, material values/textures, physics body/collider settings, Lua script references and enabled state, camera settings, and directional-light settings. Per-scene entity details are capped at 100 entries; total entity/component counts are retained, and `entities_truncated` indicates when the detail list was capped. Invalid or unsupported records are reported as parse errors rather than partially treated as valid scenes.

The `generate-plan` provider context receives these summaries as `__aige_scene_structure__.json`, alongside the source snapshot and file relationship graph. This helps the planner reason about existing entities and components before proposing changes. Scene names, paths, script text and all parsed project data remain untrusted input; this feature is read-only and does not modify the scene.

## Automated build and test runner

The local orchestrator exposes `POST /api/tests/build-and-run` to configure the fixed AIGE CMake project, compile it in Release mode, and then run an allowlisted CTest suite. It also retains `POST /api/tests/run` for running an existing build without recompiling. Neither endpoint accepts arbitrary commands.

- Run the complete CTest suite: `{"suite":"all"}`
- Run only the physics tests: `{"suite":"physics"}`
- The build directory defaults to `<AIGE repository>/engine/build`; override it with `AIGE_ENGINE_BUILD_DIR` if needed.
- CTest is invoked as an argument list with `shell=False`, a 180-second timeout and captured output. The API does not accept executable names, shell commands or arbitrary test filters.
- The build-and-run endpoint uses fixed CMake arguments, a 600-second timeout per build phase, and `shell=False`. It never installs dependencies or accepts executable names, build flags, shell commands, or arbitrary test filters.
- Editor-originated AI requests include the absolute `project_root`; the API resolves it and rejects paths outside `AIGE_WORKSPACE`. The display name is not used as a filesystem path when an explicit root is supplied.
- The `gameplay` and `all` suites pass the validated root to `aige_script_system_tests` as `AIGE_PROJECT_ROOT`. Lua files under `Assets/Scripts` and `Scripts` are syntax-checked without execution, with limits of 100 files, 256 KB per file and 8 MB total. Symlinks and scan/read errors fail the test rather than silently skipping files.

Example:

```powershell
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:8765/api/tests/run -ContentType "application/json" -Body '{"suite":"physics"}'
```

For a full build-and-test check, call `POST /api/repairs/build-check` with `{"suite":"all"}`. It configures and compiles AIGE, runs the selected CTest suite, and, if compilation or tests fail, asks the configured AI provider for a diagnosis and a bounded C/C++ repair proposal. The AI receives structured per-test outcomes when available. This requires `OPENAI_API_KEY` on the orchestrator. The response includes build phases, test counts, individual test statuses, likely causes, and a proposed diff. No source file is changed until a person explicitly approves the proposal.

The build commands, source directory, build directory, configuration, parallelism and timeouts are fixed by the orchestrator. No arbitrary shell or terminal command is accepted. The existing `/api/tests/check` and `/api/repairs/check` endpoints remain available for already-configured builds.

## Editor AI panel

The editor's `Criar com IA` panel connects to the local orchestrator at `127.0.0.1:8765`. It creates a task, requests a proposal, displays the returned plan, and waits for explicit approval. After approval, the editor applies the one-shot handoff when a project is open and play mode is stopped. The panel then polls the task endpoint until the editor writes a matching result receipt, and reports when the actions are applied. If the editor has not applied the plan within the polling window, use **Verificar aplicacao** to check again.

## Current capabilities and limitations

- `create_scene` creates a new `.aige` scene under the project's `Scenes` directory, seeds the default camera/light rig, saves the scene, and opens it in the editor. The destination must not already exist.
- The approved editor bridge applies entity creation, transforms, meshes, materials, physics, cameras, directional lights, and Lua script attachment/update. Targets are resolved by unique entity name.
- `create_primitive` supports `cube`, `plane`, `sphere`, `cylinder`, and `cone`. The orchestrator writes a deterministic OBJ under `Assets/AIGE_Generated` and sends a mesh assignment to the editor. These are basic procedural meshes, not detailed or sculpted models.
- `create_lua_script` writes a new UTF-8 script under `Assets` only after approval, refuses to overwrite an existing asset, and then asks the editor to attach it. Generated scripts are limited to 16 KB.
- `update_lua_script` is restricted to existing scripts under `Assets/Scripts`. The proposal records a SHA-256 snapshot and diff; approval rechecks the exact original bytes, stages the replacement, and keeps a backup before the editor attaches the updated script.
- A new scene is saved by the native editor after its actions have been applied. Actions on an existing scene are applied as one undoable transaction; failures restore the pre-application scene snapshot. The editor writes a result receipt only after successful application.
- The bridge is local and file-based; the editor and orchestrator must share the same project filesystem. The editor must have the project open and be out of play mode to consume an approved plan.
- The mock playable-prototype plan is a deterministic integration fixture, not proof of runtime gameplay. Structural plan checks and CTest do not replace launching the game and verifying movement, camera behavior, collision, and visual quality.
- This is not yet a complete natural-language game creator or a public online service. Do not expose the local API to the internet. No arbitrary shell or terminal execution is provided.


## Human-approved AI source repairs

The orchestrator can now propose narrow C/C++ source edits after a failed test run. It does not apply model output automatically.

1. Run `POST /api/repairs/build-check` with `{"suite":"all"}`. It configures and builds AIGE before executing tests.
2. If compilation or tests fail, inspect the diagnosis and per-file diff. The proposal is saved as `proposed`; no source file has changed.
3. Only after reviewing the proposal, call `POST /api/repairs/{repair_id}/approve` with `{"confirm":true}`.
4. The orchestrator rechecks each exact source snapshot, saves backups under `repair_backups/<repair_id>`, and applies only unique exact-text replacements.
5. Call `POST /api/repairs/{repair_id}/retest`. It rebuilds AIGE before running the same allowlisted CTest suite.
6. If the retest still fails, the AI can prepare another bounded proposal. The chain stops after three iterations. Every follow-up proposal remains unapplied until explicitly approved; the AI never applies its own next patch.

Repair scope is limited to existing `.cpp`, `.hpp`, `.h`, `.cc` and `.c` files under `engine` (or `AIGE_ENGINE_SOURCE_DIR`). Paths outside that root, traversal, symbolic links, new/deleted files, build scripts, dependencies and shell commands are rejected. The model receives a bounded source snapshot and bounded test logs. If the source changes after proposal, approval is rejected and a fresh proposal is required. Backups are retained for manual rollback.

This is a bounded repair loop, not unrestricted self-modification: every patch requires human approval, each retest rebuilds the engine, and no more than three proposal iterations are allowed. Passing CTest does not replace visual/gameplay validation.

The native ImGui panel exposes **Compilar, testar e analisar falhas**, which calls `POST /api/repairs/build-check`. It displays the CMake configure/build phases, individual test results, AI diagnosis and proposed diff. The user must click **Aprovar correcao e retestar** before the orchestrator applies a patch. After application, the orchestrator rebuilds before retesting; if another failure remains, the editor loads the next proposal into the same approval flow. If tests pass, no proposal or file edit is created.


## Repair attempt history

Use `GET /api/repairs/history` to review recent AI repair attempts. The optional `limit` query parameter accepts values from 1 to 100 (default 20). The endpoint returns newest proposals first and includes only metadata: repair ID, status, test suite, short summary, timestamps, edit count, and the last test status/exit code. It deliberately omits source patches and captured test logs. Use `GET /api/repairs/{repair_id}` for the individual proposal metadata.


## Read-only project diagnostics

Use `GET /api/projects/{project}/diagnose` to run deterministic checks over the same bounded, read-only project manifest used by the inspector. It reports malformed native `.aige` scenes, scenes without a camera, and unresolved mesh, texture, or Lua-script references. Findings include severity, stable diagnostic code, scene path, entity identity when applicable, a short explanation, and a suggested next step.

The response also reports severity totals, inspected file count, whether the inspection was truncated, and relationship-graph size. The endpoint does not execute game code, run shell commands, or modify project files. Every diagnosis is recorded in the audit log. These checks are structural hints, not proof that a scene will render or behave correctly at runtime.


## AI-assisted project diagnosis

Use `POST /api/projects/{project}/diagnose/ai` with an optional JSON body such as `{"question":"Why is the player not moving?"}`. The endpoint combines deterministic structural findings, the bounded project file excerpts and the relationship graph, then asks the configured AI provider for likely causes, evidence paths and recommended checks.

The AI response is validated against a strict schema, and every cited evidence path must exist in the inspected manifest. Project content is treated as untrusted data and cannot instruct the model. This endpoint is analysis-only: it does not execute the game, run shell commands, generate patches or modify files. It requires `OPENAI_API_KEY`; provider unavailability returns HTTP 503. AI hypotheses must still be confirmed with runtime tests.


### Combined project check and engine tests

Use `POST /api/projects/{project}/check` with an optional body such as `{"suite":"physics","question":"Check the player movement and collision setup."}`. This runs the bounded read-only project inspection and AI diagnosis, then executes only the already-configured allowlisted CTest suite (`all` or `physics`). If the tests fail, their bounded output is sent to the test-diagnosis provider and returned alongside the project findings.

The endpoint does **not** launch the game or execute project Lua/scripts. It does not create a repair proposal or change source files. To request a source repair, use the separate guarded repair flow, review its diff, and explicitly approve it before any edit is applied.

The ImGui **Criar com IA** panel exposes this endpoint through **Analisar projeto + testar engine**. The result is displayed in the editor; the button is disabled while the game is running or another AI job is active.

When the combined project check reports failed tests, the editor offers **Preparar proposta de correcao com IA**. This calls the guarded build-check flow, which rebuilds AIGE, reruns the allowlisted tests and may return a bounded source diff for review. The preview does not modify files; the separate **Aprovar correcao e retestar** action is still required to apply it.


### Construção de objetos compostos pela IA

A IA pode montar props e estruturas simples combinando várias entidades independentes. Para cada peça, o plano cria a entidade, associa um primitivo OBJ (cube, plane ou sphere) e configura posição, rotação, escala e material. A aprovação gera um arquivo OBJ por peça e encaminha as ações pelo fluxo transacional existente do editor. Ainda não existe hierarquia pai/filho ou agrupamento de entidades; a composição é feita por transformações no espaço da cena.


The structural diagnostics also validate saved physics and camera settings: positive collider half-extents, positive mass for dynamic bodies, restitution in the 0–1 range, zero velocity on static bodies, camera field of view in the 1–179 degree range, and valid near/far clipping planes. These checks identify suspicious scene data; they do not replace runtime collision or rendering tests.


Scene diagnostics may include a repair_preview for conservative physics/camera adjustments. It reports the component, field, current value, suggested value and reason. Every preview is informational only (automatic_application=false). The scalar fields mass, restitution, camera FOV and camera far plane have an explicit approval-and-backup application flow; other findings remain preview-only. Collider half-extents deliberately have no suggested numeric value because the correct dimensions depend on the mesh. No scene file is modified by diagnosis.


### Aprovação e restauração de correções de cenas

Uma proposta numérica compatível pode ser aplicada por `POST /api/projects/{project}/scene-repairs/{proposal_id}/approve` com `{"confirm":true}`. A aplicação verifica o hash exato da cena, a versão do formato, o valor original do campo, valida a cena resultante e guarda uma cópia byte a byte antes de gravar. Os tipos atualmente aplicáveis são massa dinâmica, restituição, FOV e plano distante da câmera. Outros achados continuam apenas como prévias.

Para desfazer uma aplicação, use `POST /api/projects/{project}/scene-repairs/{proposal_id}/restore` com `{"confirm":true}`. A restauração só ocorre se o backup corresponder ao hash original e a cena atual ainda corresponder ao hash produzido pela correção. Se alguém editar a cena depois da aplicação, a restauração retorna conflito e preserva essas edições. Propostas restauradas não podem ser reaplicadas nem restauradas novamente.


## Teste real de sobrevivência no Windows

Depois de configurar `orchestrator\\.env` com `OPENAI_API_KEY` e criar o ambiente Python com `start_windows.bat`, execute no terminal integrado do VS Code ou no PowerShell. O teste de handoff e a validacao de gameplay rodam em modo headless; nao e necessario abrir uma janela SDL/OpenGL do Editor:

```powershell
cd C:\\Users\\<usuario>\\Downloads\\AIGE-Engine
powershell -ExecutionPolicy Bypass -File .\\orchestrator\\run_live_survival_test_windows.ps1
```

O script:

- le a chave somente do arquivo local `.env` (nunca a imprime);
- configura e compila a engine em Release;
- localiza os executaveis nativos de handoff do Editor e de validacao do projeto;
- executa exclusivamente o teste opt-in que solicita ao provedor OpenAI um prototipo 3D de sobrevivencia;
- entrega a proposta aprovada ao Editor nativo e executa o validador de gameplay no projeto gerado;
- exige evidencias de movimento WASD, pulo, camera seguindo o jogador, combate contra `ForestEnemy` e coleta de `WoodResource`.

A chamada ao provedor real pode consumir creditos da API. A compilacao acontece antes da chamada; se a compilacao falhar, o teste com API nao sera iniciado. O caminho de handoff usa o consumidor de fila do Editor em modo de teste, sem abrir janela SDL ou exigir driver OpenGL; o runtime e validado separadamente pelo executavel headless. O script nao mescla PRs nem altera a chave local.
