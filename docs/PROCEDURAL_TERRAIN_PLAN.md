# Procedural Terrain System — Design and Implementation Plan

## Goal

Add deterministic, editable, walkable terrain to AIGE so AI-generated worlds are not limited to a flat floor made from static box colliders. The first supported terrain format is a bounded heightfield grid. This is a foundation for hills, valleys, plateaus and gentle slopes; it is not a promise of caves, overhangs, arbitrary destructible meshes or streamed open worlds.

## Current constraints confirmed in the engine

- Scene entities currently store transforms, mesh/material data and a `PhysicsComponent` whose collider is an axis-aligned box (plus the existing static ramp special case).
- `PhysicsWorld` integrates rigid bodies and resolves box contacts using a sweep-and-prune broadphase and AABB narrowphase.
- Character movement, grounded checks, stepping and support resolution iterate box bodies and ramps directly.
- The renderer imports OBJ meshes into CPU/GPU caches; scene serialization is a versioned text format (currently version 9).
- The AI planner explicitly tells the model not to claim height terrain or walkable mesh collision.

These constraints mean that generating a pretty terrain mesh alone would be misleading: the player would still fall through it. Terrain geometry, collision queries, serialization and editor/runtime integration must be delivered as a coordinated feature.

## Design decisions

1. **Heightfield as the first terrain representation.** Store a rectangular grid with bounded dimensions, horizontal cell size, world origin, and one finite height per grid sample. A heightfield represents one height per X/Z coordinate, so it cannot represent caves or overhangs.
2. **One authoritative CPU representation.** Rendering vertices and collision triangles must be derived from the same samples and the same cell diagonal convention. Do not maintain independently generated visual and collision surfaces.
3. **Deterministic generation.** Given the same seed and generation parameters, terrain samples must be identical. Use a documented integer/hash-based noise implementation rather than platform-dependent random state.
4. **Bounded resource use.** Validate grid dimensions, total sample count, finite values, cell size and height range before allocation or scene mutation. Reject oversized or malformed data cleanly.
5. **Static terrain first.** The initial terrain collider is static. Dynamic terrain deformation, per-triangle rigid bodies and runtime streaming are out of scope for the first vertical slice.
6. **Character support must use the surface.** Grounded checks, vertical falling/landing and horizontal character movement must query the heightfield surface. A mesh that only renders correctly does not count as completed terrain.
7. **Backward-compatible scenes.** Existing scene files (versions 1–9) must continue loading. Add a new scene version only when terrain data is actually serialized, and test both legacy loading and new round trips.
8. **AI integration follows engine validation.** Do not expose a terrain-generation AI action until the engine can render, save/reload, collide with and test a generated heightfield.

## Delivery stages

### Stage 1 — Pure heightfield data and deterministic generation

- Add a small terrain data module independent of OpenGL and editor UI.
- Validate dimensions and parameters before allocating.
- Generate deterministic height samples from seed and bounded parameters.
- Derive indexed triangle positions/normals using one documented cell triangulation.
- Provide a safe height/surface query at world X/Z, including clear behavior outside terrain bounds.
- Add unit tests for determinism, dimensions, invalid inputs, bounds, triangle winding, flat terrain and non-flat sample queries.

**Exit criteria:** the module is testable without a window, GPU, scene or physics world.

### Stage 2 — Scene asset and rendering

- Define a serialized terrain asset with an explicit format version and strict size limits.
- Add scene ownership/reference semantics for terrain assets without duplicating large sample arrays in unrelated components.
- Build renderer mesh data from the authoritative heightfield samples and cache/release resources safely.
- Add scene save/reload tests and renderer-independent mesh-generation tests.

**Exit criteria:** a saved terrain reopens with the same geometry data; renderer and collision consume the same samples.

### Stage 3 — Walkable heightfield collision

- Add a static heightfield collider to the physics world.
- Implement surface sampling and vertical contact resolution for dynamic bodies.
- Integrate heightfield support into grounded checks and character horizontal movement, including slope limits and edge behavior.
- Preserve existing box and ramp behavior.
- Add deterministic headless tests for falling onto flat terrain, walking uphill/downhill, jumping, landing, edge departure, and coexistence with box obstacles.

**Exit criteria:** the production character controller can traverse the generated terrain without falling through, tunneling through the surface or treating the entire terrain as one giant box.

### Stage 4 — Editor and AI authoring

- Expose a minimal terrain inspector: dimensions, cell size, seed, height amplitude and regeneration.
- Provide undo/redo and dirty-state behavior for terrain edits.
- Add a bounded approved AI action for creating/regenerating terrain only after stages 1–3 pass.
- Add an end-to-end test: approved AI plan → generated terrain asset → scene save/reload → physics traversal test.

**Exit criteria:** a user can request a small hilly region, inspect/edit it, save it, reopen it and play on it.

### Stage 5 — Quality and later expansion

- Terrain LOD, chunking and world streaming.
- Splat/biome materials, grass/foliage placement and water.
- Navigation and AI pathfinding over terrain.
- Runtime sculpting, erosion and larger-world optimization.

These are later features, not requirements for the first walkable terrain release.

## Non-goals for the first release

- Caves, tunnels, cliffs with overhangs or arbitrary triangle-mesh collision.
- Destructible or deformable terrain.
- Multiplayer terrain replication or persistence.
- Infinite worlds or chunk streaming.
- Promising that AI can generate terrain before the engine-side rendering and collision tests exist.

## Required automated coverage

The feature is not complete based on screenshots or a rendered mesh alone. CI must cover deterministic generation, malformed/oversized asset rejection, serialization compatibility, collision support, character movement, jumping/landing, and an end-to-end generated-terrain gameplay scenario. Manual Windows/GPU validation remains a separate final check.
