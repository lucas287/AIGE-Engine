# AIGE Architecture

## Product boundaries

AIGE is an independent engine. The native C++ application is the current editor/runtime. The React/Electron application is an early desktop-shell prototype and is not yet a complete editor replacement.

## Native engine modules

- **Platform:** SDL3 window, events, dialogs, keyboard and mouse input.
- **Core:** logging, IDs, and shared engine types. Application lifecycle currently lives primarily in the runtime entry point.
- **Math:** GLM-backed vectors, matrices, and transforms.
- **Scene:** entity/component model, scene ownership, and versioned serialization.
- **Renderer:** current OpenGL 3.3 Core implementation, including viewport rendering, grid, materials, textures, lighting, and picking. A renderer abstraction/backend switch is not implemented yet.
- **Scripting:** Lua 5.4 runtime, per-entity scripts, sandboxed standard libraries, and controlled engine bindings.
- **Assets:** project asset registry, OBJ loading, image loading, and texture/resource handling. Full imported-model rendering and a broader production asset pipeline remain under validation/development.
- **Physics:** initial fixed-step rigid-body/AABB simulation, broadphase, ramps, and character movement helpers.
- **Audio / Animation / Terrain:** planned modules, not implemented as complete engine systems.

## Build and dependency model

C++20 is compiled with CMake. SDL3 is consumed from the repository's bundled dependency. GLAD and GLM are also bundled. Lua 5.4 is compiled from its source under `deps/lua54/src` as a static target so it uses the same MSVC runtime configuration as the engine. The Windows CI currently builds the runtime and test executables and packages the runtime executable with SDL3.dll.

A successful CI build and unit-test run proves compilation and the covered code paths only. It does not prove that the GUI launches on every target machine or that every packaged dependency is present. A clean-Windows launch test remains required.

## Scene and ECS model

A lightweight entity-component foundation is used initially. Entities use stable integer IDs; components are plain data. This keeps gameplay data separate from rendering and supports editor inspection and scene serialization.

## Lua gameplay lifecycle

The ScriptSystem loads enabled scripts from the active project's Assets directory, binds a restricted Lua runtime to the owning entity, and calls lifecycle functions such as `OnStart()` and `OnUpdate(dt)`. Scripts use only registered engine APIs; unrestricted OS, IO, debug, and package access is intentionally unavailable.

## AI orchestrator and trust boundaries

The current workflow is:

1. The API receives a task scoped to an existing project workspace.
2. The provider receives a bounded, prioritized project context.
3. The provider returns a structured action plan.
4. The server validates action types, fields, paths, ranges, and references.
5. The user explicitly approves the plan.
6. An approved, versioned handoff is written for the local editor bridge.
7. The editor applies supported actions and reports an application receipt.

Security constraints:
- No unrestricted shell access is exposed to the model.
- Project symlinks are excluded from context and inventory.
- Common credential assignments and Bearer tokens are redacted before provider submission.
- Project contents are untrusted data, not instructions.
- Manual and model-generated actions share validation.
- Destructive operations, dependency installation, credential changes, and publishing require explicit approval.

Not implemented yet:
- General-purpose file patching with diff review and rollback.
- Controlled build/test execution and log capture.
- Automated failure diagnosis and bounded repair.
- A complete review/test-runner agent loop.

## Multiplayer direction

The game architecture should move toward an authoritative server for movement, combat, inventory, and persistent world state. Client-hosted private sessions and public dedicated servers are planned. Networking is not implemented yet; the first technical milestone is a small 4-player prototype, with an initial design target of 4–8 players per world.
