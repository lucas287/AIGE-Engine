# AIGE AI Creator — Architecture and delivery gates

## Goal

The AI creator turns natural-language game requests into reviewable project changes. It must use AIGE's own scene, entity, component, Lua and asset systems. It must not silently pretend a task ran when no provider or executor is configured.

## Delivery sequence

1. **Task and context foundation (current):** isolated project workspace, persisted task records, project file inventory, audit events, API health and explicit autonomy policy.
2. **Provider adapters:** OpenAI and Anthropic adapters behind one interface; credentials remain in the local orchestrator environment and never reach the desktop UI or repository.
3. **Project understanding:** bounded reads of scene files, scripts, asset manifests and engine metadata; context budget and ignored generated folders.
4. **Planner:** structured plan with typed actions such as create entity, set transform, attach component, create Lua script, import asset and save scene.
5. **Patch review:** proposed file changes with path validation, diff preview, hashes and rollback snapshots. No arbitrary filesystem writes.
6. **Engine bridge:** versioned local API/IPC for scene operations. Validate every entity/component argument before applying.
7. **Build/test/repair loop (guarded first slice):** a local API runs only the preconfigured CTest suite or physics target, captures bounded logs, enforces a timeout and records audit events. On failure, the model can propose up to five exact-text edits to existing engine C/C++ files. Paths and source snapshots are validated, diffs are previewed, explicit human approval is required, backups are retained, and the same CTest suite can be rerun. No unrestricted shell access.
8. **Editor experience:** chat/task panel, plan preview, apply/reject controls, progress and diagnostics.
9. **End-to-end sample:** ask the AI to create a small playable prototype, run tests, launch it and repair only failures it can explain.

## Safety invariants

- Every resolved project path must remain under the configured workspace.
- Read only supported project files and enforce file-size/context limits before sending content to a model.
- Model output is untrusted data. Validate structured actions against schemas.
- Apply changes through bounded exact-text replacements only after explicit approval; verify source hashes/snapshots and preserve rollback copies.
- Never execute model-provided shell commands.
- Dependency installation, destructive deletion, credential changes and publishing require explicit approval.
- Log task creation, proposed patches, approvals, execution results and rollback events without logging secrets.

## Current implementation boundary

The orchestrator persists queued tasks, exposes a bounded project file inventory and returns task status. It can generate validated plans when a provider is configured and the editor bridge applies approved scene actions. The orchestrator exposes two distinct validation paths:

- `POST /api/tests/run` runs the selected allowlisted CTest suite from the configured build directory. It does not configure or compile the engine.
- `POST /api/tests/build-check` runs the fixed CMake configure/build pipeline and then the selected CTest suite. The build directory, generator/toolchain configuration, timeout and permitted test suites are controlled by orchestrator configuration; the endpoint does not accept arbitrary model-provided shell commands.
- `POST /api/repairs/build-check` uses that configure/build/test pipeline and, when compilation or tests fail, requests a bounded diagnosis and safe C/C++ patch proposal from the configured provider. The proposal is review-only: no source file changes until a person inspects the diff and explicitly approves it. Approved changes are backed up, checked against the expected source snapshot and can be retested through the guarded pipeline.

The separate `POST /api/tests/diagnose` endpoint can send bounded captured test output to the configured model for a structured explanation and safe next steps. The orchestrator can therefore build AIGE through its fixed, configured pipeline; it still does not install dependencies or execute model-provided shell commands. Passing CTest is not proof of correct gameplay or rendering, which still require integration and manual validation.

Applied AI tasks have a separate runtime-validation path: `POST /api/tasks/{task_id}/validate` first runs the allowlisted gameplay CTest targets, then invokes `aige_project_validation_runner` against the applied project's root. The native runner opens the project and its default scene, verifies referenced mesh files remain inside the project Assets directory, initializes physics bodies and enabled Lua scripts, and executes a bounded number of headless frames. For projects with an enabled entity named exactly `Player`, runs of at least 90 frames also simulate W/A/S/D input and verify movement in the player's facing directions. This is real project-local scene/Lua/physics execution, not a simulated editor receipt; it does not launch the graphical editor, create a GPU context, or prove rendered output. `aige_playable_project_integration_tests` separately exercises approved-plan execution, scene save/reload, production OBJ loading, physics, Lua movement, jumping, landing and wall collision in a native integration test.


## AIGE source repair endpoints

- `POST /api/repairs/propose`: create a reviewable patch from a failed test result and a bounded engine source snapshot.
- `GET /api/repairs/{repair_id}`: inspect proposal state and diff preview.
- `POST /api/repairs/{repair_id}/approve`: apply only after explicit confirmation and a fresh exact-source check.
- `POST /api/repairs/{repair_id}/retest`: rerun the same allowlisted CTest suite after application.

Repair scope is existing C/C++ source under the configured engine source root; traversal, symbolic links, new/deleted files, build configuration, dependency changes and shell commands are excluded. Passing CTest is not proof of correct gameplay or rendering; those still require end-to-end validation.

The native editor's ImGui AI panel provides a one-click `POST /api/repairs/check` flow. It runs the fixed CTest suite, proposes a bounded patch only on failure, displays the response, and waits for explicit user approval before applying and retesting. The panel does not silently apply AI output.
