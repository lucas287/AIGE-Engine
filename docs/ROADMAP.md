# AIGE Roadmap

Este roadmap separa o que já existe no repositório do que ainda precisa ser implementado e validado.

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
- [x] Scene serialization v2 with stable IDs and v1 read compatibility
- [x] Native scene open/save dialogs
- [x] Lua 5.4 runtime initialization
- [x] Initial FastAPI orchestrator endpoints and explicit autonomy policy
- [x] Initial automated scene regression tests and Windows CI integration

## Estabilização do editor e da fundação

- [ ] Confirm all current Windows CI jobs and automated scene tests pass
- [ ] Build and manually validate the latest revision on the target Windows machine
- [x] Add undo snapshots for hierarchy actions, Inspector edits, keyboard transforms and transform gizmo drags
- [x] Confirm before discarding unsaved changes when opening another scene
- [x] Confirm before closing the editor, with save, discard and cancel choices
- [ ] Manually validate save/discard/cancel behavior when closing the editor
- [x] Use shared callback state to avoid accessing a destroyed editor from asynchronous file-dialog callbacks
- [x] Preserve native file-dialog errors and distinguish them from user cancellation
- [ ] Manually validate native open/save dialogs on the target Windows machine
- [ ] Add project creation/opening and recent-project management
- [ ] Add project structure for Assets, Scenes and Scripts
- [ ] Add an asset browser and asset import pipeline
- [ ] Add runtime/editor automated smoke tests

## Engine systems

- [ ] Render imported meshes instead of rendering every entity as a placeholder cube
- [ ] Materials, textures, lighting and shader management
- [x] Configure a 24-bit depth buffer and use physical pixel dimensions for the OpenGL viewport
- [ ] Manually validate depth behavior and HiDPI scaling on the target Windows machine
- [ ] Lua engine bindings, script components and hot reload
- [ ] Physics and collision
- [ ] Audio
- [x] Lua player movement prototype with normalized diagonal movement, sprint and yaw-relative movement
- [ ] Animation and full character controller
- [ ] Terrain, navigation and world streaming

## AI development workflow

- [x] Initial scoped AI task endpoint and explicit autonomy safety policy
- [ ] ChatGPT and Claude provider adapters
- [ ] Agent task planner and project context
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
