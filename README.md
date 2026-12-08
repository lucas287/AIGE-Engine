# AIGE — AI Game Engine (v0.2 architecture foundation)

AIGE is an independent 3D engine project. It does not use Unity, Unreal, or Godot as its engine.
Third-party libraries are limited to infrastructure building blocks (window/input, graphics loader,
math, scripting). AIGE owns its engine architecture and runtime systems.

## Stack
- C++20: engine core and runtime
- SDL3: window creation and input events
- OpenGL 3.3 Core: first graphics backend (Vulkan can be added later)
- GLAD: OpenGL function loader
- GLM: math
- Lua 5.4: gameplay scripting
- Python/FastAPI: AI orchestration
- Electron + React + TypeScript: desktop editor

## Current milestone
v0.2 establishes engine module boundaries, a minimal ECS, transform math, a camera, renderer
abstraction, Lua runtime, and a safer AI task API. It is an architecture foundation, not yet a
finished renderer/editor. The next step is compiling and validating against installed dependencies.

## Build prerequisites (Windows)
- Visual Studio 2022 with Desktop development with C++
- CMake 3.24+
- SDL3 development package
- Lua 5.4 development package
- GLM headers
- GLAD generated for OpenGL 3.3 Core (or replace with a pinned package)

Configure CMake package paths as needed:
```powershell
cmake -S engine -B engine/build -DCMAKE_PREFIX_PATH="C:/dev/SDL3;C:/dev/lua"
cmake --build engine/build --config Debug
```

## AI service
```powershell
cd orchestrator
py -m venv .venv
.venv\Scripts\activate
pip install -r requirements.txt
copy .env.example .env
uvicorn app.main:app --reload --host 127.0.0.1 --port 8765
```

API keys belong in `.env`, never in source control or the desktop frontend.
The model adapters are deliberately interfaces/stubs until credentials and provider choices are configured.

## Safety model
Autonomy is bounded:
- AI file edits are restricted to a project workspace.
- Tool execution uses an allowlist.
- Diffs are reviewed and logged.
- Deleting projects, installing dependencies, changing credentials, and publishing builds require approval.
- Lua scripts run without unrestricted OS libraries in the intended runtime configuration.
