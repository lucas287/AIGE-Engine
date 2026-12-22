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

- [x] Render valid imported OBJ mesh references through the viewport's real GPU mesh path (missing/invalid assets retain a logged fallback; GPU behavior still needs manual validation)
- [ ] Manually validate imported OBJ rendering, missing-asset fallback, and scene reopen on the target Windows GPU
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
- [x] AI construction placement solver: deterministic bounded nearby search, terrain validation, static-collider clearance and explainable failure codes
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
- [x] Orchestrator AI Creator lifecycle regression: plan, explicit approval, native-editor handoff contract and result receipt (this API test simulates the editor receipt)
- [x] Applied-project headless validation endpoint: opens the actual project/default scene, initializes project-local physics and Lua scripts, executes bounded frames, and simulates WASD for a conventionally named Player; does not launch the graphical editor or GPU renderer
- [x] Native playable-project integration regression: approved-plan execution, scene save/reload, production OBJ loading, physics, Lua movement, jumping, landing and static-wall collision
- [ ] Deeper task decomposition by user intent and existing project state
- [ ] Proposed code changes as reviewable patches
- [x] Controlled CMake configure/build + allowlisted CTest pipeline and approval-gated repair proposal/retest loop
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
