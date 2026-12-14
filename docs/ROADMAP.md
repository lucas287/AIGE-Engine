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
- [ ] Character-controller movement integrated with collision resolution
- [ ] Audio
- [x] Lua player movement prototype with normalized diagonal movement, sprint and yaw-relative movement
- [x] Lua physics bridge for grounded checks and jumping
- [ ] Animation and full character controller
- [ ] Terrain, navigation and world streaming

## AI development workflow

- [x] FastAPI task service, persisted task status and audit events
- [x] Bounded project file inventory and context collection
- [x] OpenAI Chat Completions provider adapter with strict structured output
- [x] Deterministic mock provider for tests without an API key
- [x] Typed action planner with action-specific validation
- [x] Explicit approval and versioned one-shot editor handoff
- [x] Editor Criar com IA panel and application receipt polling
- [ ] Anthropic provider adapter
- [x] Prioritized text context with included-file list, skipped-file counts and explicit context budgets
- [x] Exclude file and directory symlinks from AI context collection and project inventory
- [x] Redact common credential assignments and bearer tokens before provider submission
- [x] Treat project file contents as untrusted data in the AI provider prompt
- [x] Share strict action validation between manual and AI-generated plans
- [x] Add regression coverage for symlink isolation and credential-redaction preservation (execution pending)
- [ ] Reviewable general file patches, diff preview and rollback snapshots
- [ ] Expanded versioned editor bridge for additional engine systems
- [ ] Controlled build/test execution with allowlisted commands and captured logs
- [ ] Failure diagnosis, bounded repair attempts and safe rollback
- [ ] Verified end-to-end run: generate, approve, apply, build, launch and play a small prototype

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
