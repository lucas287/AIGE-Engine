# AI construction placement solver

## Objective

Move construction placement from model-guessed coordinates to a deterministic engine-side search. The model should describe the intended structure and constraints; AIGE should find and validate a feasible position before the user approves the plan.

This is a proposal-time helper, not autonomous scene mutation. The existing approval and transactional execution flow remains authoritative.

## Inputs

- Requested anchor position and optional preferred facing.
- Footprint half-width and half-depth in world units.
- Vertical clearance / collider half-height.
- Terrain entity and terrain sampling data.
- Maximum terrain slope and height variation.
- Existing static collider bounds (world-space AABBs, matching the current physics approximation).
- Search radius, grid spacing, and candidate budget with hard upper bounds.

## Deterministic search

1. Generate candidate offsets around the requested anchor in expanding rings. Start at the requested point, then search nearby cells in a stable clockwise order.
2. Reject candidates outside terrain bounds.
3. Sample the heightfield footprint and reject excessive slope or height variation.
4. Compute the candidate world-space AABB and reject strict overlaps with existing static colliders. Ignore the candidate entity itself; ignore dynamic bodies.
5. Apply a configurable clearance margin so structures do not merely touch or leave unusable gaps.
6. Return the first valid candidate under the deterministic ordering. Do not silently move an object when the request did not opt into auto-placement.

## Result contract

A successful result must include:
- chosen world position;
- candidate index and search offset;
- sampled terrain height and footprint slope/height variation;
- minimum distance to the nearest static collider;
- validation checks performed.

A failed result must include a stable reason code such as:
- `terrain_bounds_exhausted`
- `terrain_slope_exceeded`
- `terrain_height_variation_exceeded`
- `static_collider_blocked`
- `candidate_budget_exhausted`

No result may be reported as successful if the candidate budget is exhausted or any required input is invalid.

## Safety and compatibility

- Keep all search parameters bounded and validate finite numeric values.
- Never bypass plan approval, path validation, scene rollback, or existing collision checks.
- Preserve current explicit-position behavior unless an action explicitly requests automatic placement.
- Use the same axis-aligned collision convention as the current AABB physics implementation; document that rotation is not included.
- Do not treat the AI's own spatial warnings as proof of a valid placement.
- Terrain and collider data must come from the inspected project/scene, not model-invented values.

## Required automated tests

- Requested point is already valid: return it unchanged.
- First candidate blocked: select the next deterministic free candidate.
- All nearby candidates blocked: return a stable failure without changing the scene.
- Reject candidates outside terrain bounds.
- Reject slope and height variation violations.
- Respect vertical separation and ignore dynamic colliders.
- Respect clearance margin and strict boundary-touch semantics.
- Identical inputs produce identical candidate ordering and result.
- Candidate budget is enforced.
- Explicit placement remains unchanged when auto-placement is not requested.

## Delivery gate

Implement the pure deterministic solver first, then integrate it into plan validation behind an explicit opt-in field. Add schema and C++ validation only after the solver contract and tests are stable. The existing executor collision check remains as a final defense. Merge only when both Windows Build and Orchestrator Tests pass on the exact PR head SHA.


## Implemented engine core (2026-12-26)

The first native C++ stage is implemented in `aige/ai/ConstructionPlacement.hpp` and
`src/ai/ConstructionPlacement.cpp` as the pure function
`solveConstructionPlacement`. It reuses the existing `Heightfield` sampling and
footprint analysis and accepts a snapshot of static collider AABBs. It does not
mutate a scene and is not yet wired into the approved-plan protocol.

The native solver checks the requested anchor first, then deterministic clockwise
square rings. It returns the chosen position, grid offset/index, sampled height,
footprint measurements, candidate count, nearest static-collider distance, or a
stable failure code. Search radius, grid spacing, numeric coordinates, obstacle
extents, and candidate budget are bounded. Dynamic colliders are ignored, strict
boundary touching is permitted, and clearance expands the candidate bounds.

A dedicated CTest target covers unchanged placement, blocked-anchor fallback,
stable ordering, terrain bounds, slope and height-variation rejection, dynamic
collider filtering, touching/clearance semantics, budget exhaustion, invalid
input, and repeatability.

**Next stage:** connect this solver to the AI Creator's explicit opt-in placement
request using inspected scene terrain and collider data. Preserve the existing
explicit-coordinate path when auto-placement is not requested, and retain native
executor collision validation as the final defense.


## Native approved-plan integration (2026-12-27)

The opt-in path is now carried end-to-end for a terrain-aware `set_transform`:
the orchestrator accepts `auto_place=true` together with
`terrain_entity_id`, `position`, `terrain_footprint_half_extents`,
`terrain_max_slope_degrees`, and `terrain_max_height_variation`. It serializes
the bounded search settings into the approved-plan record. For this terrain-aware
case, the orchestrator deliberately does not pre-shift the requested position;
the native editor has the authoritative live scene and performs the search.

The native action parser accepts the explicit `AUTO` extension only when the
terrain footprint contract is complete. The approved-plan executor reconstructs
the referenced heightfield, snapshots static scene colliders, invokes
`solveConstructionPlacement`, and applies the chosen world position. Existing
explicit terrain snapping remains unchanged when `auto_place` is omitted or
false. The executor's footprint/collider overlap check remains as a final
defense, and any failure rolls back the scene snapshot.

The dedicated native tests cover parser bounds, deterministic obstacle avoidance,
and rollback when no candidate is available. Orchestrator tests cover serialization
of the opt-in fields and rejection of incomplete terrain-auto-placement requests.
