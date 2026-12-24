# AI Creator — execution coverage matrix

This document distinguishes model output, orchestrator translation, native editor execution, and runtime evidence. An action being accepted by the planner does not by itself prove that it was applied or that gameplay works.

## Supported plan-to-editor bridge

| User intent / planner action | Orchestrator output | Native editor operation | Evidence / boundary |
|---|---|---|---|
| Create a scene (`create_scene`) | `CREATE_SCENE` | Creates a fresh scene, applies the approved actions, saves it under `Scenes/`, opens it, then writes a receipt | Shared protocol fixture and native executor test cover scene creation protocol; live GUI/editor consumption is not yet exercised by the live-provider test |
| Create an entity (`create_entity`) | `CREATE_ENTITY` | Creates a named scene entity | Shared fixture exercises Player, Main Camera, and Sun |
| Create a primitive (`create_primitive`) | Generates a bounded OBJ asset and emits `SET_MESH` | Loads the OBJ from project `Assets` and assigns it to the entity | Existing integration tests cover generated OBJ assets; this is not arbitrary model import |
| Create a composite (`create_composite`) | Expands bounded parts into entities, primitive OBJ assets, transforms, materials, and optional physics | Applies the resulting ordinary entity/component actions | Composite is orchestration-side expansion, not a native `CREATE_COMPOSITE` command |
| Create procedural terrain (`create_terrain`) | `CREATE_TERRAIN` with bounded dimensions and generation parameters | Generates and stores a heightfield terrain component | Native executor uses the production heightfield generator; terrain-aware placement can validate footprint, slope, height variation, and static-collider overlap |
| Move / rotate / scale (`set_transform`) | `SET_TRANSFORM` | Updates transform; optionally samples terrain and validates a construction footprint | Native executor tests cover transform application; terrain-aware placement has dedicated validation |
| Set appearance (`set_material`) | `SET_MATERIAL` | Sets base color, roughness, and metallic values | Material parameters are range-validated |
| Assign mesh (`set_mesh`) | `SET_MESH` | Assigns a project-relative OBJ mesh | Editor checks that the resolved file remains inside `Assets` |
| Configure collision / physics (`set_physics`) | `SET_PHYSICS` | Applies box collider extents, mass, restitution, gravity, and static/dynamic state | Playable-project runner separately checks movement, jumping, and landing |
| Configure camera (`set_camera`) | `SET_CAMERA` | Applies camera projection and primary-camera selection | Shared fixture checks a primary camera component; follow behavior is a separate runtime concern |
| Configure directional light (`set_directional_light`) | `SET_DIRECTIONAL_LIGHT` | Applies color and intensity | Shared fixture checks the component is present |
| Add interaction (`set_interactable`) | `SET_INTERACTABLE` | Applies enabled state, prompt, and interaction distance | Component creation is supported; a complete gameplay interaction loop is not implied |
| Generate Lua (`create_lua_script`) | Writes a bounded `.lua` file under `Assets`, emits `ATTACH_LUA_SCRIPT` | Validates the Lua source and attaches the script | Shared fixture checks persistence and native component assignment; behavior still needs runtime testing |
| Attach existing Lua (`attach_lua_script`) | `ATTACH_LUA_SCRIPT` | Validates the project-relative file and attaches it | Does not generate or repair source |
| Update existing Lua (`update_lua_script`) | Stages a new version plus an approval-time backup, emits `UPDATE_LUA_SCRIPT` | Validates staged source and original snapshot, then replaces the file with rollback protection | Explicit approval and snapshot matching are required |

## End-to-end evidence levels

1. **Planner / API tests:** validate structured actions, plan approval, path constraints, and persistence in an isolated temporary project. The live OpenAI smoke test is opt-in and requires `AIGE_RUN_LIVE_PROVIDER_TESTS=1` plus `OPENAI_API_KEY`; ordinary CI does not spend provider credits.
2. **Native protocol / executor tests:** parse the same versioned approved-plan fixture used by Python and apply its actions through the production scene executor. These tests do not launch the editor UI.
3. **Playable-project integration tests:** save and reopen a scene, then exercise the headless runner for movement, jump, landing, and camera-related metrics.
4. **Still not proven by these tests:** a live model response being consumed by an interactive editor session, rendered visual quality, a complete interaction/gameplay loop, multiplayer, large-world streaming, NPC/boss AI, or a full game generated from an unconstrained natural-language brief.

## Safety and architecture constraints

- C++20 and Lua 5.4 remain the engine implementation foundations.
- The model produces structured data only; the native editor parses a versioned, bounded protocol.
- Project paths and generated assets are constrained to the project; Lua updates require explicit approval and snapshot checks.
- No model-provided shell commands are executed.
- A task must not be described as a playable, completed game solely because a plan was generated or approved.

## Next acceptance milestone

Add a reproducible test that exercises the editor's plan-consumption and receipt lifecycle without depending on a human clicking through the GUI, then retain a separate manual visual/runtime check for rendering and feel. After that, run the opt-in live-provider test with a locally configured key to connect real model output to the same native execution path.
