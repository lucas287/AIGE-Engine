# AI Creator: implementation audit

Audit snapshot: 2026-12-25  
Audited revision: `feat/ai-creator-prefab-library` at `aa5e1d7295af18666e4258834348616579bdbb14`  
Base branch revision: `main` at `263db80c158b3ee1659867ceebd7082834409e67`

## Executive summary

The project is not starting over. The current feature branch contains a long, cumulative implementation stack on top of `main`. GitHub reports this revision as 214 commits ahead of `main`, while the relevant pull requests remain open and unmerged. Therefore, these capabilities exist on review branches and are **not yet part of the default branch**.

The latest prefab/environment/settlement revision has passing Orchestrator Tests and Windows Build workflows, including CMake configuration, compilation, automated C++ tests, and Windows packaging. These CI results do not prove live-provider behavior, GUI rendering, or a human-playable game generated from an arbitrary prompt.

## Evidence levels

Use these labels when describing capability:

- **Engine/runtime support**: native C++/Lua code can execute or persist the feature.
- **AI plan support**: the structured planner can request the feature through a bounded action.
- **Automated evidence**: a deterministic test exercises the relevant code path.
- **Live/visual evidence**: a real provider response is consumed by the GUI editor and the resulting game is visually inspected and played. This last level is not established by ordinary CI.

## Implemented on the current cumulative PR stack

| Area | Current capability | Evidence boundary |
|---|---|---|
| Core editor/project | Scene/entity editing, transforms, project and scene save/load, OBJ and image assets, materials, camera and directional light | Native engine features and tests; GUI visual quality still requires manual inspection |
| Scripting | Lua 5.4 sandbox, gameplay scripts, input actions, script creation and approved script updates | Runtime tests and approved-plan tests; not arbitrary script correctness |
| Character/physics | Basic rigid-body/character physics, movement, jumping, gravity, landing, collision checks | Headless native gameplay integration; physics remains a bounded/basic implementation |
| Camera | First-/third-person support and generated follow-camera/player-controller contracts | Production Lua integration and deterministic contract tests; no GPU/rendered framing proof |
| Survival building blocks | Inventory, health APIs, interactables, resource harvesting and crafting helpers | Existing runtime APIs and selected integration tests; not a complete survival game loop |
| AI plan safety | Structured bounded actions, ordered-reference validation, explicit approval, atomic one-time plan claim, receipts, recovery and rollback paths | Orchestrator/native regression tests |
| Generated structures | Allowlisted procedural prefabs: trees, rocks, bushes, crates, barrels, fences, campfires, houses, watchtowers, bridges, walls and paths | Prefab expansion into ordinary editable scene entities |
| Generated environments | Seeded forest, rocky area, camp and ruins layouts | Orchestrator tests; procedural primitive layouts, not authored high-detail assets |
| Generated settlements | Seeded hamlet/outpost layouts with houses, fence/wall, tower and road/access path | Orchestrator tests; compact layouts, not a full settlement simulation |

## What is not yet proven or remains incomplete

1. **Arbitrary prompt-to-playable-game workflow**: there is a bounded plan/action pipeline and a deterministic playable vertical-slice fixture. This is not proof that an arbitrary natural-language request reliably becomes a complete game.
2. **Real-provider-to-editor end-to-end**: the OpenAI smoke test is opt-in and requires a locally configured API key. Ordinary CI does not call the live provider. No claim is made that a live provider plan was consumed by the GUI editor and played.
3. **GUI and visual quality**: headless tests do not validate rendered output, lighting quality, model appearance, camera composition, input focus, or editor interaction.
4. **Assets and art**: procedural primitives/prefabs are available. High-detail imported/generated character and environment art, skeletal animation, and a full asset pipeline are not established by this audit.
5. **Complete gameplay systems**: inventory/crafting/harvesting building blocks exist, but complete combat, enemy/boss behavior, NPC routines, quests, factions, progression, and balanced survival loops are not proven as integrated systems.
6. **Large-world and online systems**: world streaming, navigation/pathfinding, multiplayer/network replication, server authority, and persistence for shared worlds are not proven.
7. **Other engine systems**: audio, skeletal animation, advanced rendering, and production-grade physics are not established as complete.

Items above are evidence gaps or known scope boundaries, not a claim that no experimental code exists anywhere in a branch.

## Pull-request and integration status

- `main` is still at `263db80c158b3ee1659867ceebd7082834409e67`.
- The cumulative AI Creator branch audited here is 214 commits ahead of `main`.
- The current prefab PR is #198, based on PR #197's branch, and remains open/unmerged.
- The recent stack includes independent audit/validation work (#163–#168) and a cumulative chain of follow-up fixes/tests/features (#169–#198).
- The repository has many other open PRs, including older unrelated work. Do not assume every open PR belongs in this AI Creator stack or merge them indiscriminately.
- No PR is merged by this audit.

## Pull-request dependency map (audited open stack)

The recent AI Creator work is not one flat set of interchangeable PRs. The observed branch topology is:

- Independent against `main`: #163 (capability-layer reporting), #164 (post-apply reference verification), #165 (strict playable-project validation), #166 (audit baseline), and #168 (validation gating).
- Validation-runner chain: #165 → #167 → #169 → #170 → #171 → #172 → #173 → #174 → #175 → #176 → #177 → #178 → #179 → #180 → #181 → #182.
- Live-plan/receipt chain: #182 → #184 → #185 → #186 → #187 → #188 → #189 → #190 → #191 → #192 → #193 → #194 → #195 → #196 → #197 → #198.
- #183 (execution coverage matrix) is a sibling of #184, based on #182; it is not in the #184→#198 chain.

This map is why merging arbitrary PRs by number is unsafe. A merge plan must account for base/head ancestry, overlapping files, branch freshness and each exact head's CI. The independent PRs should be reviewed individually; the long validation chain should be integrated as a coherent stack after confirming its base ancestry. This audit does not close, retarget or merge any PR.

## Immediate priorities (avoid repeating completed work)

### P0 — Integrate and stabilize the existing stack
1. Review the dependency chain and identify the minimal safe merge sequence.
2. Resolve independent PRs against the current main branch and remove stale/duplicate PR clutter only after confirming their contents.
3. Preserve the C++20 + Lua 5.4 architecture and keep the bounded approval/security model.
4. Re-run CI on each final integration SHA; do not infer main-branch readiness from a green PR branch alone.

### P1 — Prove the real AI creation path
1. Run the opt-in live-provider test with a locally configured key (never paste secrets into chat).
2. Capture the exact provider plan and validate all entity, terrain, script and asset references.
3. Hand the approved plan to the native editor, verify the receipt and persisted project, then launch the generated project.
4. Produce a machine-readable report that distinguishes planned, executed, persisted, and runtime-verified results.

### P2 — Close real gameplay gaps
Prioritize one coherent vertical slice over more isolated prefab types: player, world, interactable resource, inventory transfer, crafting, health/damage, one enemy behavior, win/lose condition, save/reload, and repeatable playtest evidence.

### P3 — Expand world and production systems
Only after the vertical slice is proven: navigation, NPC behavior, animation, audio, world streaming, multiplayer architecture, and visual asset pipeline.

## Coherent mock survival slice expansion

The deterministic offline/mock generation path was expanded to exercise more than movement and resource collection:
- Player receives a HealthComponent and a left-mouse melee action that targets living health-bearing entities.
- A ForestEnemy is generated with a visible primitive mesh, dynamic gravity-enabled physics, health, and a bounded chase/attack/return Lua controller.
- The player retains the existing movement, jump, camera, wood pickup and crafting behavior.
- Orchestrator tests verify that the enemy script and health components are persisted only through the approved-plan path and that the resulting handoff includes both actors.

This is a stronger deterministic editor-plan fixture, not a claim that the real OpenAI provider has generated or visually played the same result. The native C++ melee and enemy AI script tests already exercise their respective runtime behaviors independently; the remaining integration milestone is to execute this combined approved mock plan through the actual editor/runtime and verify a complete win/lose loop.

## Additional regression found during the follow-up audit

The opt-in live-provider smoke test contained a latent test-only defect: after validating the generated Player controller, its persistence assertion referenced an undefined local variable. Ordinary CI skipped the live-provider test, so the issue was not exercised by the normal test suite.

The follow-up change extracts Player-script selection into `_get_live_player_script_action`, requires exactly one Player Lua script, and adds deterministic tests for missing, duplicate and valid script selection. The live smoke test now uses that helper before checking the generated asset persisted to the isolated project.

This does not simulate a live provider call. The real-model smoke test remains opt-in and still requires `AIGE_RUN_LIVE_PROVIDER_TESTS=1` plus a locally configured `OPENAI_API_KEY`.

## Current CI result for the audited prefab revision

Commit `aa5e1d7295af18666e4258834348616579bdbb14`:
- Orchestrator Tests: passed (workflow run #633).
- Windows Build: passed (workflow run #1326), including CMake configure, compile, automated tests, and Windows package artifact.

These results validate the tested branch revision only. They do not merge it into `main` and do not substitute for live-provider or GUI playtesting.


## Follow-up audit — 2026-12-26

The implementation progressed beyond the original audit snapshot:

- PR #199 adds a combined production-Lua survival loop test: gathering wood/stone, crafting an axe, melee combat, enemy chase/attack, enemy defeat, player defeat protections, and save/reload persistence.
- PR #200 adds a serialized 33-action survival plan and exercises the native approved-plan executor, scene save/reload, production Lua runtime, resource collection, crafting, combat and persistence.
- PR #201 adds editor default camera/light rig handling. The editor now inserts only missing defaults when a generated scene plan does not provide its own camera or directional light. The production helper is exercised by integration tests for both supplied and missing rig elements.
- Windows Build workflow #1355 passed on PR #201 head `8035fad1592e3031b3ff3b259929dfbfb95e9364`, including CMake configuration, editor compilation, automated C++ tests and Windows package creation. PR #201 remains open and unmerged.

### Remaining evidence gap — actual GUI editor consumption

The new tests still do not instantiate the graphical editor and drive its private `processApprovedAiPlan` method through a real SDL/ImGui session. They prove the production native executor and runtime, and PR #201 tests the production default-rig helper, but they do not prove the complete GUI handoff, visual result, or a real OpenAI-generated arbitrary game.

### Next engineering priority

Avoid adding more isolated prefab/action types. The next milestone should make the editor handoff observable and testable: extract the approved-plan processing lifecycle behind a testable coordinator used by `Editor::processApprovedAiPlan`, then test claim → validation → native apply → scene/project persistence → receipt → recovery using the same production coordinator. Keep GUI rendering as a separate visual acceptance test. The opt-in live-provider test remains a distinct final proof step and must never run in ordinary CI or require secrets in the repository.

## Follow-up audit — 2026-12-26 (approved-plan lifecycle and rollback)

The work has progressed through the editor's durable plan lifecycle and failure handling. These PRs remain open and unmerged:

- **PR #202** extracts the approved-plan queue lifecycle into the production `ApprovedPlanCoordinator` used by `Editor::processApprovedAiPlan`. Tests cover claim, parsing, exact claimed-byte verification, success receipt publication, cleanup, invalid-plan quarantine, interrupted-plan recovery and blocked recovery. Its integration coverage uses the production coordinator with the shared playable fixture.
- **PR #203** adds a project-boundary regression: a prepared plan cannot be finalized against a different project root, and can still be completed against its original project afterward.
- **PR #204** exercises a late native execution failure after an earlier entity creation. The executor restores the scene snapshot, leaves the processing marker without a success receipt, and startup recovery blocks automatic replay.
- Windows Build workflow **#1378** passed on PR #204 head `8d2ce8f67390b77b25c871453a4447b0ca4ba954`. CMake configuration, Windows compilation, automated C++ tests, Windows packaging and artifact publication all succeeded.

The current dependency chain now extends:
`#198 → #199 → #200 → #201 → #202 → #203 → #204`.
PR #183 remains a sibling of the earlier receipt chain. None of these PRs is merged by this audit; a green PR workflow is not evidence that the feature is already present on `main`.

### What the latest tests prove — and do not prove

The tests now provide evidence for:
- A shared 33-action survival plan reaching the native executor and Lua runtime, with scene save/reload and gameplay checks.
- A production queue coordinator claiming and completing a plan, publishing a receipt only after the caller reports persistence, and recovering only a matching completed operation.
- Project-root binding, exact processing-file byte checks before completion, scene snapshot rollback after a late executor failure, and no automatic replay when execution fails.

They still do **not** drive the actual SDL/ImGui editor session through `processApprovedAiPlan`, validate the rendered scene visually, or prove that a live OpenAI-generated arbitrary prompt becomes a playable game. The coordinator's completion API also relies on its caller to have successfully persisted the scene/project before requesting a success receipt; the headless coordinator test does not independently inspect the editor's in-memory state or GUI.

### Next priority

Do not add more isolated prefab types just to increase action count. The highest-value remaining proof is the real editor handoff: exercise the production path that validates asset/script paths, applies the approved plan, commits Lua updates, persists the scene and project startup scene, and only then publishes the receipt. Keep the GUI/rendering acceptance test separate, and keep live-provider testing opt-in with credentials configured locally rather than in the repository or chat.
