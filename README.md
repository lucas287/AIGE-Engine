# AIGE — AI Game Engine

AIGE is an independent 3D game engine and editor. It does not use Unity, Unreal, or Godot as its engine. Third-party libraries provide platform, graphics, math, UI, and scripting infrastructure; AIGE owns its engine architecture and runtime systems.

## Stack
- C++20: engine core, scene, editor, and runtime systems.
- SDL3: window creation, dialogs, keyboard, and mouse input.
- OpenGL 3.3 Core: current graphics backend.
- GLAD and GLM: OpenGL loading and mathematics.
- Dear ImGui: dockable native editor interface.
- Lua 5.4: gameplay scripting, compiled from the source bundled in `deps/lua54/src`.
- Python/FastAPI: AI planning and local editor orchestration.
- React, Vite, and Electron: early desktop-shell prototype; not yet a complete replacement for the native C++ editor.

## Current capabilities

The native C++ editor/runtime currently includes:
- Dockable editor with viewport, hierarchy, inspector, console, and asset browser.
- Entity creation, selection, duplication, deletion, transforms, undo, and redo.
- Project and scene creation, save/load, and versioned scene serialization.
- OBJ loading pipeline, image textures, and editable material properties; full imported-mesh rendering still requires further end-to-end validation.
- Directional light and camera components.
- Initial rigid-body/AABB physics, character movement helpers, jumping, and static ramp support.
- Sandboxed Lua gameplay scripts with engine input and physics bindings.
- Play mode with mouse capture, relative mouse movement, and Esc to return to the editor.
- AI task planning, bounded project context, validated action plans, explicit approval, and a local editor bridge.

The Python orchestrator can generate and validate plans, create bounded review-only source patches, run fixed CMake/CTest operations after explicit approval, parse build diagnostics, and request read-only AI analysis or a proposed correction. It does not provide unrestricted file editing, arbitrary shell access, or autonomous repair. The Electron shell remains an early prototype; its AI diagnostics panel can analyze a supplied error, create a reviewable diff, and apply it only after a separate explicit confirmation. The native C++ editor remains the actual 3D viewport.

## Third-person camera example

The reusable script at `engine/scripts/third_person_camera.lua` provides a mouse-orbit camera that follows an entity named `Player`.

1. Create or import a player entity and name it exactly `Player`.
2. Create a camera entity, add a Camera component, and mark it as the primary camera.
3. Copy the example script into the project's `Assets/Scripts` folder and attach it to the camera.
4. Start Play mode with F6. Move the mouse to orbit; press Esc to stop and return to the editor.

The player movement example is `engine/scripts/character_controller.lua`. It uses the default WASD, Shift, and Space input actions and the physics character movement API. Add a dynamic, gravity-enabled physics body to the player and static physics bodies to the floor and obstacles.

## Build prerequisites (Windows)

- Windows 10/11 x64.
- Visual Studio Build Tools with the Desktop development with C++ workload (MSVC).
- CMake 3.24 or newer.
- Dependencies already tracked in this repository under `deps/` and `engine/external/`.

Configure and build from the repository root:

```powershell
cmake -S engine -B engine/build -A x64
cmake --build engine/build --config Release --parallel 2
ctest --test-dir engine/build -C Release --output-on-failure
```

CMake uses the bundled SDL3, GLM, GLAD, and Lua 5.4 sources. Lua is compiled as part of the project so it uses the same MSVC runtime configuration as AIGE. Do not link the old precompiled `lua54.lib` alongside the static-runtime build.

## Windows CI package

The Windows workflow builds the runtime, runs the C++ tests, and publishes an `AIGE-Windows-x64` ZIP artifact. A successful CI build does not replace a manual launch test on a clean Windows machine. The current package still requires that smoke test before it can be considered release-ready.

Open the repository's **Actions** tab, select the successful **Windows Build** run, and download `AIGE-Windows-x64` under **Artifacts**. Artifacts expire according to the workflow retention setting.

## AI orchestrator

```powershell
cd orchestrator
py -m venv .venv
.venv\Scripts\activate
pip install -r requirements.txt
copy .env.example .env
uvicorn app.main:app --reload --host 127.0.0.1 --port 8765
```

API keys belong in the local `.env` file and must never be committed. The orchestrator can use a mock provider for local flow testing or an OpenAI provider when configured with `OPENAI_API_KEY`.

## Safety model

AI autonomy is bounded:
- Project context and generated files are restricted to the project workspace.
- Proposed editor actions are validated before approval.
- Applying a plan requires explicit human approval.
- Lua gameplay scripts run in a sandbox without unrestricted OS or file-system libraries.
- Shell access is disabled.
- File patch proposals are limited to existing UTF-8 text files with approved extensions and bounded sizes; applying one requires explicit confirmation, a fresh source-hash check, and a backup.
- Build/test execution is limited to fixed CMake and CTest commands in an existing configured build directory; each run requires explicit approval and has time/output limits.
- Build diagnostics and AI analysis are bounded and read-only. AI patch proposals never apply automatically; a separate patch approval and a separate build approval are required.
- Automatic failure repair loops, unrestricted file editing, arbitrary shell access, and autonomous retries are not implemented.
- Deleting projects, installing dependencies, changing credentials, and publishing builds require approval.

## Project status

See [docs/ROADMAP.md](docs/ROADMAP.md), [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), and [docs/STATUS.md](docs/STATUS.md) for verified capabilities, limitations, and next milestones.
