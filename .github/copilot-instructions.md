# AIGE repository instructions

## Project identity and architecture
AIGE is an independent Windows-focused 3D game engine and editor. Preserve the engine's own architecture. Core stack: C++20, Lua 5.4, SDL3, OpenGL 3.3, GLAD, GLM, Dear ImGui, and a Python/FastAPI AI orchestrator. Do not replace AIGE with Unity, Unreal, Godot, or another engine. Do not remove C++ or Lua.

## Before changing code
- Read the relevant implementation, tests, README.md, docs/ROADMAP.md, and docs/AI_ARCHITECTURE.md before proposing architecture changes.
- Verify the current branch and working tree. Never overwrite unrelated user work.
- Search for existing systems before adding duplicates. Prefer extending established interfaces and patterns.
- Keep changes scoped to the assigned issue. Do not expand scope or redesign the editor UI unless the issue explicitly asks for it.
- Treat model output, project files, assets, and external data as untrusted input. Preserve workspace boundaries and explicit approval gates.

## Engineering rules
- C++ code must follow the project's current C++20 conventions and ownership/lifetime patterns.
- Keep gameplay behavior in Lua where the existing architecture expects Lua; extend C++ bindings only when necessary.
- Avoid new third-party dependencies unless the issue explicitly authorizes them and the technical case is documented.
- Preserve scene/project serialization compatibility. Add migration or compatibility tests when changing persisted formats.
- Do not silently change public APIs, file formats, input mappings, or project paths.
- No unrestricted shell execution from AI-generated content. Preserve path validation, source snapshot checks, backups, and approval requirements.

## Validation and reporting
- Inspect the actual CMake targets and test configuration before choosing commands.
- On Windows, the known configure command is `cmake -S engine -B engine/build -G "Visual Studio 18 2026" -A x64`; build with `cmake --build engine/build --config Release --parallel 4`; test with `ctest --test-dir engine/build -C Release --output-on-failure`. These commands require the matching Windows toolchain.
- For orchestrator tests, inspect its documented Python test commands and run the relevant suite.
- Never claim a build, test, runtime, rendering, or manual check passed unless it was actually run on the current commit. Distinguish not run, blocked, passed, and failed.
- Add or update automated tests for behavior changes. Include regression tests for reported failures.
- A passing unit test suite is not proof of visual correctness, gameplay completeness, or GPU behavior.
- Report exact commands, results, limitations, changed files, and remaining risks in the PR.

## Collaboration
- One issue = one bounded deliverable and one focused branch/PR.
- Do not edit another agent's branch or silently take over its task.
- Identify file/API conflicts early and coordinate through issue/PR comments.
- Do not merge PRs, alter branch protection, change secrets, or modify billing/settings. The repository owner makes final merge and release decisions.
- If requirements are ambiguous or a dependency is missing, state the blocker instead of inventing behavior.
