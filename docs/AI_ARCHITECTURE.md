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

## Current AI Creator planning capabilities

The current planner uses a shared capability registry exposed at `GET /api/capabilities`. It distinguishes native actions, Lua-composable gameplay, partial domains, and systems that are not implemented in the runtime. The generated plan is compared against that registry rather than assuming every requested system exists.

When a requested, supported domain remains incomplete after the first model response, the Orchestrator can run up to two bounded completion passes. Each pass receives the current plan, relevant project context, the capability contract, and only the remaining gaps. Exact duplicates are ignored; conflicting actions are not silently substituted. The combined proposal still goes through the ordinary plan validator and remains subject to explicit user approval.

See [AI Creator plan completion](AI_CREATOR_PLAN_COMPLETION.md) for limits, report fields, and evidence boundaries.

## Safety invariants

- Every resolved project path must remain under the configured workspace.
- Read only supported project files and enforce file-size/context limits before sending content to a model.
- Model output is untrusted data. Validate structured actions against schemas.
- Apply changes through bounded exact-text replacements only after explicit approval; verify source hashes/snapshots and preserve rollback copies.
- Never execute model-provided shell commands.
- Dependency installation, destructive deletion, credential changes and publishing require explicit approval.
- Log task creation, proposed patches, approvals, execution results and rollback events without logging secrets.

## Current implementation boundary

The orchestrator persists queued tasks, exposes a bounded project file inventory and returns task status. It can generate validated plans when a provider is configured and the editor bridge applies approved scene actions. The allowlisted test-runner endpoint is available at `POST /api/tests/run`; it runs CTest from the configured build directory and returns captured output. The `POST /api/tests/diagnose` endpoint can send bounded captured output to the configured model for a structured explanation and safe next steps. The repair endpoints can propose bounded C/C++ source edits after a failed test. They do not apply model output automatically: a human must review the diff and explicitly approve it. The approved patch is backed up and can be retested through the same allowlisted CTest suite. The orchestrator still does not build the engine, install dependencies, or execute model-provided shell commands.


## AIGE source repair endpoints

- `POST /api/repairs/propose`: create a reviewable patch from a failed test result and a bounded engine source snapshot.
- `GET /api/repairs/{repair_id}`: inspect proposal state and diff preview.
- `POST /api/repairs/{repair_id}/approve`: apply only after explicit confirmation and a fresh exact-source check.
- `POST /api/repairs/{repair_id}/retest`: rerun the same allowlisted CTest suite after application.

Repair scope is existing C/C++ source under the configured engine source root; traversal, symbolic links, new/deleted files, build configuration, dependency changes and shell commands are excluded. Passing CTest is not proof of correct gameplay or rendering; those still require end-to-end validation.

The native editor's ImGui AI panel provides a one-click `POST /api/repairs/check` flow. It runs the fixed CTest suite, proposes a bounded patch only on failure, displays the response, and waits for explicit user approval before applying and retesting. The panel does not silently apply AI output.


### Dependency-aware execution phases

The execution preview keeps a stable presentation order but no longer treats that
order as a mandatory serial schedule. Each phase exposes its action indices and
depends only on other phases that contain proven prerequisites in the action-level
dependency graph (for example, a script phase that targets an entity created by the
world phase). Independent phases can therefore be reviewed or advanced in parallel
after approval, while entity/script creation dependencies remain explicit.
This is scheduling metadata only: it does not execute actions or bypass the
existing whole-plan approval and editor handoff safeguards.


### Execution waves

The phase DAG is also projected into stable topological execution waves. A wave
contains every currently-ready phase whose proven prerequisites are satisfied by
earlier waves; independent phases share a wave. Unknown prerequisites and cycles
are rejected rather than silently serialized. The waves are planning metadata only:
the current editor handoff still requires approval of the complete bounded plan and
does not execute phases concurrently.
