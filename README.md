# AIGE — AI Game Engine

AIGE is an independent 3D game engine and editor. It does not use Unity, Unreal, or Godot as its engine. Third-party libraries provide platform, graphics, math, UI, and scripting infrastructure; AIGE owns its engine architecture and runtime systems.

## Stack
- C++20: engine core, scene, editor, runtime systems
- SDL3: window creation, dialogs, keyboard and mouse input
- OpenGL 3.3 Core: graphics backend
- GLAD and GLM: OpenGL loading and math
- Dear ImGui: dockable desktop editor interface
- Lua 5.4: gameplay scripting
- Python/FastAPI: AI planning and local editor orchestration

## Current capabilities
- Dockable editor with viewport, hierarchy, inspector, console, and asset browser.
- Entity creation, selection, duplication, deletion, transforms, undo and redo.
- Project and scene creation, save/load, and versioned scene serialization.
- OBJ meshes, image textures, and editable material properties.
- AI-generated procedural OBJ primitives: cube, plane, sphere, cylinder, and cone, usable as building blocks for composite props and environments.
- AI Lua script creation and approved updates to existing scripts, with source diffs and snapshot checks. Updates are staged separately; the editor validates Lua syntax and confirms the original has not changed since approval before replacing it, while retaining the previous version as a backup.
- AI composite blueprints: one reviewed plan action can describe up to 20 named parts with local offsets, rotation, scale, and material; the orchestrator expands it into independent editable entities and generated meshes.
- Directional light and camera components.
- Configurable `InteractableComponent` support in the editor and approved AI Creator plans, including enabled state, a non-empty prompt (up to 127 characters), and a maximum interaction distance greater than zero and up to 1000 world units; settings persist through scene save/load and are discoverable by Lua gameplay scripts.
- Lua inventory and health APIs with bounded item stacks, cross-entity pickup transfer, consumable use, and data-driven crafting helpers (`engine/scripts/consumables.lua` and `engine/scripts/crafting.lua`).
- One-time resource harvesting example (`engine/scripts/resource_pickup.lua`): a successful pickup transfers the item to the player and disables that resource's `InteractableComponent`; the disabled state is stored in the scene and survives save/load.
- Basic rigid-body physics, character movement, jumping, and static ramp support.
- Sandboxed Lua gameplay scripts with input actions.
- Play mode with mouse capture, relative mouse movement, and Esc to return to the editor.
- AI task planning, project context, validated action plans, explicit approval, and a local editor bridge.
- A starter-game generation flow that can assemble a playable third-person setup in the open scene: floor and collision, player mesh and physics, movement/jump Lua, primary orbit camera, and directional light. The mock provider supplies this bounded example for testing without an API key; the OpenAI provider plans from the user's request and inspected project context.
- Automated gameplay integration tests that run the production Lua character controller through ScriptSystem and PhysicsWorld, checking W/S movement, solid-wall blocking, grounded/airborne jumping, gravity, and landing without launching the graphical editor.
- One-call AI build-and-test diagnosis endpoint: the orchestrator runs the fixed CMake configure/build pipeline, executes an allowlisted CTest suite, and sends bounded failure output to the AI for a structured diagnosis without applying code changes.

## AI composite blueprints

The planner can describe a multi-part prop with one `create_composite` action instead of manually emitting every entity, primitive, transform, and material action. A blueprint contains a safe object name, an optional world-space origin, and 1–20 uniquely named parts. Each part selects an allowlisted primitive (cube, plane, sphere, cylinder, or cone), a local position offset, rotation in radians, positive scale, bounded material values, and an optional `collision` flag. When enabled, the orchestrator adds a static box collider sized from that part's scale; collidable dimensions are capped to the engine's supported physics bounds, and world-space offsets are checked after combining the blueprint origin and part offset. Decorative parts remain non-physical by default.

The orchestrator expands the blueprint into the existing editor action format. Parts remain independent scene entities (there is no parent/child hierarchy yet), so each can be selected and edited separately. Generated meshes and scene changes are still only staged after explicit approval; the blueprint itself does not execute or modify the project when proposed.

## AI composite spatial checks

Before a generated composite plan is approved, the orchestrator reports substantial overlaps between its generated static colliders. The check compares conservative axis-aligned bounds from collider sizes and world positions; it ignores rotation and is advisory, not a reason to reject a plan. Intentional intersections (such as joined building pieces) may be reported and should be reviewed; merely touching faces are not flagged. Warnings are included as `spatial_warnings` on the proposed task and do not alter the generated scene.

## First- and third-person camera example
The reusable script at `engine/scripts/third_person_camera.lua` provides a mouse-look camera for an entity named exactly `Player`, with a third-person orbit and first-person mode.

1. Create or import a player entity and name it exactly `Player`; add a mesh and a dynamic, gravity-enabled physics body.
2. Create a camera entity, add a Camera component, and mark it as the primary camera.
3. Attach `engine/scripts/third_person_camera.lua` to that camera.
4. Start Play mode with F6. Move the mouse to look around and press **V** to switch between third and first person. In first person, the Player mesh is hidden without disabling the entity, its physics, or its scripts. Press **V** again to restore third person; press Esc to stop and return to the editor.

The player movement example is `engine/scripts/character_controller.lua`. It uses the default WASD, Shift, and Space input actions and the physics character movement API. Add static physics bodies to the floor and obstacles.

## Build prerequisites (Windows)
- Visual Studio Build Tools with the Desktop development with C++ workload
- CMake 3.24+
- SDL3, Lua 5.4, GLM, and GLAD dependencies configured for the engine

Configure package paths as needed:
```powershell
cmake -S engine -B engine/build -DCMAKE_PREFIX_PATH="C:/dev/SDL3;C:/dev/lua"
cmake --build engine/build --config Debug
```

## AI orchestrator
```powershell
cd orchestrator
py -m venv .venv
.venv\Scripts\activate
pip install -r requirements.txt
copy .env.example .env
uvicorn app.main:app --reload --host 127.0.0.1 --port 8765
```

API keys belong in the local `.env` file and must never be committed. The orchestrator can use a mock provider for local flow testing or an OpenAI provider when configured with `OPENAI_API_KEY`.

## Automated gameplay checks

The orchestrator accepts `suite: "gameplay"` on the test and project-check endpoints. This runs only the preconfigured physics, Lua runtime, script-system, and playable-project integration CTest targets. In addition to loading the production `engine/scripts/character_controller.lua` and checking movement, wall collision, jumping, gravity, and landing, the playable-project integration test builds a representative AI-generated project fixture, validates its plan and project-bound assets, saves and reloads the scene, imports its meshes, creates physics bodies, and executes the production Lua player and camera scripts. It checks WASD movement, sprint, diagonal normalization, jumping and landing on procedural terrain, and collision against a generated wall. This is a deterministic headless engine integration test using a controlled fixture; it does not launch the graphical editor, validate rendered visuals or GPU behavior, or execute every arbitrary user-generated project.

## AI project diagnostics

The read-only project diagnosis checks native scene structure, unresolved mesh/script/texture references, physics collider and body settings, camera clipping/FOV values, and directional-light limits. It also identifies ramp components configured on dynamic bodies, which the engine rejects. Conservative repair suggestions are previews only; scene files are never changed by diagnosis and every future repair must be explicitly reviewed and approved.

The preview-only scene repair API is available at `POST /api/projects/{project}/scene-repairs/propose` with `scene_path`, `finding_code`, and `entity_id`. It re-reads and parses the exact native scene, verifies that the requested deterministic finding still exists, and stores a SHA-256 snapshot hash plus the current and suggested values. Retrieve the record with `GET /api/projects/{project}/scene-repairs/{proposal_id}`. The endpoint rejects unsafe paths, symlinks, incomplete/invalid scenes, ambiguous entities, and findings without a concrete safe suggestion. It does not modify the scene. Apply a supported scalar proposal with `POST /api/projects/{project}/scene-repairs/{proposal_id}/approve` and `{ "confirm": true }`. Application is limited to dynamic-body mass, restitution, camera vertical FOV, and camera far plane. The endpoint rechecks the exact SHA-256 snapshot, verifies the selected field still has its proposed original value, validates the edited scene, creates an original-scene backup outside the project, and only then atomically replaces the scene. Stale proposals are rejected; unsupported repair types remain preview-only. No edit occurs without explicit confirmation.

## Safety model
AI autonomy is bounded:
- Project context and generated files are restricted to the project workspace.
- Proposed editor actions are validated before approval.
- Applying a plan requires explicit human approval.
- Lua gameplay scripts run in a sandbox without unrestricted OS or file-system libraries.
- Deleting projects, installing dependencies, changing credentials, and publishing builds require approval.
