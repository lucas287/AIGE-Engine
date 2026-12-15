# AIGE — Verified Status

Last checked: 2026-12-15  
Repository: [lucas287/AIGE-Engine](https://github.com/lucas287/AIGE-Engine)  
Working branch: `ai-creator-context-roadmap`  
Validated commit: `0b3488a3ea6c3aa86b0178e54b5473b236fde529`

## Verified by CI

Latest runs for the validated commit:

- [Windows Build #49604938262](https://github.com/lucas287/AIGE-Engine/actions/runs/49604938262): passed on commit `0b3488a3ea6c3aa86b0178e54b5473b236fde529`.
  - MSVC x64 CMake configure and C++ compilation: passed.
  - All 10 C++ CTest targets: passed, including Lua instruction-budget and per-entity script-isolation coverage.
  - Windows ZIP package preparation and artifact publication: passed.
  - PE dependency report generated and inspected.
- [Desktop Shell Build #49604938352](https://github.com/lucas287/AIGE-Engine/actions/runs/49604938352): passed.
- [Orchestrator Tests #49571832205](https://github.com/lucas287/AIGE-Engine/actions/runs/49571832205): passed, 80 tests (previous recorded run; orchestrator code was not changed in this validation).

The latest published artifact is `AIGE-Windows-x64` (artifact ID `16909364592`, 2,167,263 bytes, SHA-256 `71a075bb823715a82fc5bf9d38ececd843c6c3e5abbc36fef350494096e2cfc0`); it expires on 2026-12-29. The earlier artifact remains historical.

## Windows package inspection

The downloaded ZIP contains `aige_runtime.exe`, `SDL3.dll`, `BUILD-INFO.txt`, and `DEPENDENCIES.txt`. Build metadata confirms Release x64, C++20/MSVC static CRT, and Lua 5.4 compiled from bundled sources. The executable's reported PE imports include `SDL3.dll` and Windows system libraries (`WINHTTP.dll`, `KERNEL32.dll`, `USER32.dll`, `SHELL32.dll`, `IMM32.dll`). SDL3 imports standard Windows system libraries. No additional non-system DLL was listed by the dependency report.

This is a static import-table review only. It does not prove successful startup, dynamically loaded dependencies, graphics-driver compatibility, or editor behavior on a clean Windows machine.

## Latest Lua hardening validation

- Every Lua protected execution path now routes through the instruction-budget wrapper.
- ScriptSystem regression test verifies that one entity's Lua runtime failure does not stop another entity's script from updating.
- Both changes passed all 10 C++ CTest targets in Windows Build #49604938262.

## Recently verified implementation

- Native C++ editor serializes a bounded snapshot of the currently open in-memory scene for AI planning, including unsaved scene changes.
- Snapshot includes entity identity, transforms, mesh path, material, physics, Lua script, camera, and directional-light data.
- Snapshot is capped at 200 entities and 48 KiB; the orchestrator validates the scene format before storing it.
- Planner context identifies the live editor snapshot as authoritative over saved scene files when they differ.
- Snapshot is read-only context: it does not itself modify the scene. Proposed editor actions still require explicit approval.
- Python integration tests cover live-scene inclusion and rejection of malformed snapshots.

## Important qualification

CI proves that this commit compiles in the Windows runner, the automated suites pass, and the package workflow completes. It does **not** prove that the packaged executable launches on a clean Windows installation, that every transitive runtime dependency is present, or that the editor behaves correctly with the target GPU and drivers. The actual editor-to-orchestrator interaction also remains to be smoke-tested on the target PC.

## Current repository layout

- `engine/`: native C++20 engine/editor, Lua integration, and C++ tests.
- `orchestrator/`: Python/FastAPI AI planning service, bounded patching, controlled build/test runner, and diagnostics.
- `desktop/`: early React/Vite/Electron shell; some controls remain placeholders.
- `deps/`: bundled third-party dependencies.
- `docs/`: architecture, roadmap, and verified status.

## Known limitations

- OpenGL 3.3 is the only implemented rendering backend.
- Full imported OBJ rendering must be verified end-to-end in the editor/runtime.
- Physics is an initial AABB-based implementation, not a production physics engine.
- Character movement and Lua bridges exist, but full controller/animation behavior needs testing and improvement.
- Audio, skeletal animation, terrain/world streaming, and navigation are not complete.
- AI editor actions are limited to supported typed operations and require approval.
- AI file changes are bounded proposals with diff review, source-hash checks, backups, and explicit approval; automatic repair loops are not implemented.
- Build/test execution is limited to fixed CMake/CTest operations and requires preview plus approval.
- The Electron shell is not a complete editor and includes placeholder controls.
- Multiplayer networking is not implemented.
- The dark-fantasy survival RPG is a planned game, not a current playable product.

## Immediate next actions

1. Run a clean-Windows launch smoke test for the inspected package.
2. Manually verify viewport, camera, save/load, OBJ import, Lua scripts, Play mode, and the AI live-scene handoff.
3. Fix defects found by those tests before adding large new engine features.
4. Add repeatable smoke/integration tests for startup and core editor flows.
5. Keep development on the working branch until reviewed; do not merge into `main` automatically.
