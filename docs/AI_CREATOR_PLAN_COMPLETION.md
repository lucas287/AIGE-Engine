# AI Creator — bounded multi-pass plan completion

## Why this exists

A single model response can omit a requested subsystem even when the engine already has the actions or Lua APIs needed to build it. The Orchestrator now compares the first proposal with the capability registry and can request a narrowly scoped completion pass before returning the plan for review.

This is static plan completion, not autonomous execution and not proof that the resulting game works.

## Flow

1. Generate the initial structured action plan.
2. Compare requested domains with the registry in `orchestrator/app/capabilities.py`.
3. Select only requested domains that are still `missing`, `partial`, or `scriptable` and whose support is not `unsupported`.
4. Send a bounded completion context containing:
   - the same authoritative capability catalog;
   - selected project context that fits the context budget;
   - the exact actions already proposed;
   - the remaining domains and their evidence notes.
5. Ask the provider to add only missing actions. Existing actions are immutable context.
6. Merge exact new actions, discard exact duplicates, and reject conflicting actions targeting the same identity.
7. Validate entity/terrain creation order after each accepted completion pass.
8. Recalculate domain coverage, then send the combined plan through the existing full plan validator.
9. Return the plan and completion report. The user must still explicitly approve it before the Editor handoff.

## Bounds and failure behavior

- At most **2** completion-provider calls per generated plan.
- Completion context is capped at **60 KiB**.
- The combined source plan cannot exceed **100 actions**.
- Unsupported domains are never sent for completion. They remain visible in the final report.
- A provider outage, invalid completion response, context overflow, action-limit overflow, or invalid entity references stops completion. The valid first proposal is retained when possible and the report requests review.
- A second pass may revisit a domain that remains incomplete after the first pass; the fixed round budget prevents an unbounded loop.
- The merge never silently replaces an existing action. Conflicting actions are counted and left for human review.

## API result

`POST /api/tasks/{task_id}/generate-plan` returns and persists `plan_completion_report` alongside `task_decomposition_report` and `plan_reference_report`.

The completion report includes:

- `status`: `covered` or `review_required`;
- `rounds` and `max_rounds`;
- `attempted_domains`;
- `added_actions`, `duplicate_actions`, and `conflicting_actions`;
- `stop_reason`;
- `remaining_domains` and `unsupported_domains`;
- `provider_error` only when an optional completion pass fails.

`GET /api/capabilities` exposes the capability contract used by both generation and coverage reporting.

## Evidence limits

A domain marked `covered` means only that the proposed action types and required inline Lua API patterns were found. It does not prove script correctness, successful Editor application, scene rendering, playable controls, performance, or multiplayer behavior. Those require the separate runtime and live-provider end-to-end tests documented in `AI_CREATOR_LIVE_E2E.md`.
