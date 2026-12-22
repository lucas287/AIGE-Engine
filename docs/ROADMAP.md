# AIGE Roadmap

Este roadmap separa o que já existe no repositório do que ainda precisa ser implementado e validado. Itens marcados como validação manual dependem de teste no Windows com a GPU do usuário.

## Fundação implementada

- [x] v0.1 project scaffold and desktop shell
- [x] v0.2 C++ module boundaries and CMake build
- [x] ECS foundation with stable entity IDs
- [x] Transform components and basic camera controls
- [x] SDL3 window and OpenGL 3.3 renderer
- [x] Basic 3D entity rendering, grid and editor viewport
- [x] Dear ImGui editor with Hierarchy, Inspector and Console
- [x] Basic entity creation, deletion, duplication and selection
- [x] Basic undo/redo history
- [x] Scene serialization with versioned backward compatibility
- [x] Native scene open/save dialogs
- [x] Lua 5.4 runtime initialization
- [x] Initial FastAPI orchestrator endpoints and explicit autonomy policy
- [x] Automated scene regression tests and Windows CI integration

## Estabilização do editor e da fundação

- [x] Windows CI build and automated tests pass on the latest verified revision
- [ ] Build and manually validate the latest revision on the target Windows machine
- [x] Undo snapshots for hierarchy actions, Inspector edits, keyboard transforms and transform gizmo drags
- [x] Confirm before discarding unsaved changes when opening another scene
- [x] Confirm before closing the editor, with save, discard and cancel choices
- [ ] Manually validate save/discard/cancel behavior when closing the editor
- [x] Safe shared callback state for asynchronous file-dialog callbacks
- [x] Preserve native file-dialog errors and distinguish them from user cancellation
- [ ] Manually validate native open/save dialogs on the target Windows machine
- [x] Project creation/opening and recent-project management
- [x] Project structure for Assets, Scenes and Scripts
- [x] Asset browser and initial asset import pipeline
- [ ] Expand import pipeline and add runtime/editor automated smoke tests

## Engine systems

- [ ] Render imported meshes in the viewport instead of relying on placeholder geometry in all cases
- [x] Material components, texture loading, texture cache/reload, lighting and shader support (initial implementation)
- [x] Configure a 24-bit depth buffer and use physical pixel dimensions for the OpenGL viewport
- [ ] Manually validate depth behavior, texture rendering and HiDPI scaling on the target Windows machine
- [x] Lua engine bindings, script components and play-mode execution
- [ ] Script hot reload
- [x] Initial physics and AABB box collision system (fixed-step, gravity, restitution and broadphase)
- [x] Character-controller movement integrated with collision resolution (headless integration covers W/S, wall blocking, jumping, gravity and landing)
- [ ] Audio
- [x] Lua player movement prototype with normalized diagonal movement, sprint and yaw-relative movement
- [x] Lua physics bridge for grounded checks and jumping
- [ ] Animation and full character controller
- [x] Deterministic heightfield terrain generation, scene persistence, rendering and character collision (initial implementation)
- [x] Editor controls to generate, regenerate and remove terrain with bounded dimensions, seed and noise settings
- [x] AI terrain-generation action with bounded approval and execution
- [x] Explicit terrain-aware object placement using sampled height and configurable clearance
- [x] Terrain-aware construction validation for slopes, footprints and overlapping static colliders
- [ ] AI construction placement solver: search nearby terrain-valid positions, enforce clearance and return explainable placement failures
- [ ] Terrain collision caching, navigation and world streaming

## AI development workflow

- [x] Initial scoped AI task endpoint and explicit autonomy safety policy
- [ ] ChatGPT and Claude provider adapters
- [x] Bounded project context inspection and relationship-aware context selection for AI plans
- [x] Auditable context report on generated plans (included/omitted files, byte limits, scan truncation and scene relationships)
- [x] Deterministic multi-step execution plan with ordered phases, action references and dependencies
- [x] Deterministic semantic ranking of project context files against the user's instruction
- [x] Deterministic task-intent coverage report comparing requested domains, existing project evidence and proposed actions (review hint; not a completeness guarantee)
- [x] Explicit action-level prerequisites for scene, entity and script creation where dependencies are provable
- [ ] Deeper task decomposition by user intent and existing project state
- [ ] Proposed code changes as reviewable patches
- [ ] Controlled build/test execution and repair loop
- [ ] User approval for destructive actions and publishing

## First game: dark fantasy survival RPG

- [ ] Player character and first-/third-person camera switching
- [ ] Combat, weapons, magic and equipment
- [ ] Inventory, gathering, crafting and building
- [ ] Enemy behavior and challenging, fair boss AI
- [ ] Exploration, regions, dungeons and RPG progression
- [ ] Save/load of game progress

## Multiplayer direction

- [ ] Hybrid model: private worlds hosted by players/invitations and public servers
- [ ] Authoritative server for combat, movement, inventory and world state
- [ ] First network prototype with 4 players against one boss
- [ ] Expand initial world capacity to 4–8 players
- [ ] Persistence, server operations, anti-cheat and network optimization

## Packaging and release

- [ ] Reproducible Windows developer package
- [ ] Installer and first-run project setup
- [ ] Performance profiling and stability pass
- [ ] Document supported hardware and current limitations

## AI Creator — auditoria de ponta a ponta (baseline 2026-12-22)

Esta seção evita retrabalho: os itens abaixo distinguem suporte existente na engine, ações disponíveis ao AI Creator e evidência de validação. Marcar um recurso como existente não significa que o AI Creator consiga criá-lo automaticamente nem que o resultado esteja validado visualmente.

### Capacidades já existentes — não reimplementar

- [x] C++20 engine e Lua 5.4 runtime.
- [x] Cena/projeto: criação, serialização, abertura e salvamento.
- [x] Plano aprovado, validação de referências pré-execução, executor e recibo de aplicação do editor.
- [x] Inventário de arquivos/contexto limitado e relatório de cobertura de intenção/domínios.
- [x] Validação headless do projeto gerado via `aige_project_validation_runner`.
- [x] Relatório de referências pós-aplicação (PR #164; checks aprovados no SHA registrado no PR).
- [x] Separação entre suporte de runtime da engine e disponibilidade de ações dedicadas no AI Creator (PR #163; checks aprovados no SHA registrado no PR).
- [x] Visibilidade persistente de malha, alternância de câmera em primeira/terceira pessoa, interação, inventário Lua e exemplos de coleta/crafting/combate/perseguição (PR #162 integrado).

### Gaps confirmados para o fluxo AI Creator

- [ ] Criar um teste automatizado que execute o binário `aige_project_validation_runner` sobre um projeto gerado pelo fluxo de plano aprovado; o teste de integração nativo atual valida executor/runtime, mas não invoca diretamente esse runner.
- [ ] Cobrir resultados negativos do runner com projetos controladamente incompletos (sem Player, sem corpo dinâmico, sem câmera primária, sem luz e sem suporte de chão), verificando código de saída e JSON.
- [ ] Garantir que o relatório pós-aplicação não trate inspeção truncada como verificada; manter resultado `inconclusive` quando a inspeção não cobre o projeto inteiro.
- [ ] Verificar relações reais entre entidades, componentes e scripts, além da existência por nome/caminho.
- [ ] Testar o ciclo completo: pedido → plano → aprovação → handoff → recibo do editor → execução → salvamento → reabertura → runner → relatório final.
- [ ] Adicionar um caso de regressão que garanta que nenhum domínio não suportado seja reportado como concluído.
- [ ] Validar manualmente no editor Windows a renderização de malhas, câmera, iluminação e materiais; runner headless não cria contexto GPU e não comprova resultado visual.

### Limites conhecidos da validação atual

- O runner headless carrega o projeto, cena, assets de malha, scripts Lua, corpos físicos e executa simulação limitada; verifica Player dinâmico, câmera primária, luz direcional, aterrissagem e WASD.
- A existência de uma câmera primária não prova que seu enquadramento acompanha corretamente o jogador; a contagem de script na câmera é informativa, não uma prova de comportamento.
- A existência de uma luz direcional não prova que a iluminação esteja visualmente correta.
- O teste nativo de integração existente exercita o executor de plano, salvamento/reabertura, carregamento de OBJ, física, Lua e alternância de câmera; ele não é um teste do transporte real entre orquestrador e editor.
- Não marcar criação completa de jogo como concluída até existir evidência do ciclo ponta a ponta e validação gráfica manual.

### PRs de auditoria conhecidos

- PR #161: documentação do limite entre build-check e execução de testes, e regressão de posicionamento; aberto, não integrado.
- PR #163: separa suporte de runtime e ações do AI Creator; checks aprovados, aberto, não integrado.
- PR #164: verifica referências após aplicação e preserva estado inconclusivo para inspeção incompleta; checks aprovados, aberto, não integrado.
- PR #165: fortalece o runner para exigir Player dinâmico, câmera primária, luz direcional e aterrissagem; build Windows e 23 testes CTest aprovados, aberto, não integrado.

### Regra contra retrabalho

Antes de implementar qualquer capacidade, conferir esta seção, os testes existentes e o código atual. Preferir completar integração, evidência e cobertura de regressão em vez de criar uma segunda implementação de cena, física, câmera, inventário, executor ou runtime Lua.

