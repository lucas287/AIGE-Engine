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
7. **Build/test loop (first slice implemented):** a local API runs only the preconfigured CTest suite or the physics test target, captures bounded logs, enforces a timeout and records an audit event. Build orchestration, bounded retries and AI failure diagnosis remain future work. No unrestricted shell access.
8. **Editor experience:** chat/task panel, plan preview, apply/reject controls, progress and diagnostics.
9. **End-to-end sample:** ask the AI to create a small playable prototype, run tests, launch it and repair only failures it can explain.

## Safety invariants

- Every resolved project path must remain under the configured workspace.
- Read only supported project files and enforce file-size/context limits before sending content to a model.
- Model output is untrusted data. Validate structured actions against schemas.
- Apply changes through patches and preserve rollback copies.
- Never execute model-provided shell commands.
- Dependency installation, destructive deletion, credential changes and publishing require explicit approval.
- Log task creation, proposed patches, approvals, execution results and rollback events without logging secrets.

## Current implementation boundary

The orchestrator persists queued tasks, exposes a bounded project file inventory and returns task status. It can generate validated plans when a provider is configured and the editor bridge applies approved scene actions. The allowlisted test-runner endpoint is available at `POST /api/tests/run`; it runs CTest from the configured build directory and returns captured output. The `POST /api/tests/diagnose` endpoint can send bounded captured output to the configured model for a structured explanation and safe next steps. Neither endpoint builds the engine, retries repairs or modifies source code automatically.
