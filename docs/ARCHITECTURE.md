# AIGE Architecture

## Engine modules
- Platform: SDL3 window, events, keyboard/mouse input.
- Core: application lifecycle, logging, time and IDs.
- Math: GLM-backed vectors/matrices and transform.
- Scene: entity/component model and scene ownership.
- Renderer: backend-neutral interface; OpenGL backend is first.
- Scripting: Lua 5.4 runtime and controlled engine bindings.
- Assets: future resource import/cache/serialization.
- Physics, Audio, Animation: future independent modules.

## ECS decision
A lightweight entity-component-system foundation is used initially. Entities are stable integer IDs;
components are plain data. This keeps gameplay data separate from rendering and makes future
serialization and editor inspection easier.

## AI agent workflow
1. Planner converts a request into bounded tasks.
2. Builder proposes file patches through workspace-scoped operations.
3. Reviewer inspects the patch and checks constraints.
4. Test runner runs only allowlisted commands in the project workspace.
5. The user approves destructive actions and publishing.

Neither model provider receives unrestricted shell or filesystem access.
