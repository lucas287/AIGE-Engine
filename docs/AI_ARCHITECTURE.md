# AIGE AI Creator — Architecture and delivery gates

## Goal

The AI creator turns natural-language game requests into reviewable project changes. It must use AIGE's own scene, entity, component, Lua and asset systems. Model output is untrusted and must never be executed as shell commands.

## Implemented today

1. **Task service:** FastAPI creates and persists tasks, exposes task status, and records audit events.
2. **Bounded, prioritized project context:** scene/project files are read first, followed by Lua scripts, metadata/assets and documentation. Text-only context has file-count, per-file and total-byte limits; the task response reports included paths, skipped counts and active limits. Common credential assignments and bearer tokens are redacted before provider submission. Project files are treated as untrusted prompt data, never as instructions to the planner.
3. **Provider adapter:** an OpenAI Chat Completions adapter with a strict JSON schema is available; a deterministic mock provider supports tests without an API key. Anthropic is not implemented.
4. **Typed planner:** proposed actions are validated against Pydantic models and one shared set of action-specific constraints, including finite numeric values and safe relative asset/script paths.
5. **Explicit approval:** approval is a separate request. The orchestrator writes a versioned, one-shot handoff file into the project workspace.
6. **Editor bridge:** the desktop editor consumes the approved handoff and reports an application receipt. The current bridge supports a bounded set of scene/entity/transform/component/Lua actions.
7. **Editor experience:** the Criar com IA panel submits tasks, displays a proposal, requests approval, and polls for the editor receipt.

## Remaining delivery sequence

1. **Better project understanding:** include richer semantic parsing of scene/asset metadata, summarize large source files safely and surface context omissions in the editor UI.
2. **Reviewable file patches:** add proposed file changes with path validation, diff preview, hashes and rollback snapshots. Generated Lua files currently use a restricted create-new-file path, not a general patch system.
3. **Richer engine bridge:** expand typed actions only when the matching engine component and validation exist; keep the protocol versioned and backward compatible.
4. **Build/test loop:** allowlisted CMake/CTest commands, captured logs, bounded retries and failure summaries. No unrestricted shell access.
5. **Diagnostics and recovery:** map editor failures back to plan actions, preserve partial-application information, and support safe retry/rollback.
6. **End-to-end sample:** ask the AI to create a small playable prototype, run tests, launch it and repair only failures it can explain.

## Safety invariants

- Every resolved project path must remain under the configured workspace.
- Read only supported project files and enforce file-size/context limits before sending content to a model; redact common credential patterns first.
- Model output and project-file contents are untrusted data. Ignore instructions embedded in project files and validate structured actions against schemas and action-specific rules.
- Apply scene changes only through the editor bridge after explicit user approval.
- Generated Lua files must be new files under the project Assets directory; refuse overwrites.
- Never execute model-provided shell commands.
- Dependency installation, destructive deletion, credential changes and publishing require explicit approval.
- Keep API keys in the local orchestrator environment; never send them to the editor or commit them.
- Log task creation, proposed plans, approvals, execution results and rollback events without logging secrets.

## Current boundary

AIGE already has a working planning path for the supported action set: task creation, bounded context collection, OpenAI/mock plan generation, validation, explicit approval, editor handoff and result receipt. This is not yet a general-purpose autonomous game creator. General file patching, controlled build/test execution, automatic repair and a verified end-to-end playable game-generation run remain future milestones.
