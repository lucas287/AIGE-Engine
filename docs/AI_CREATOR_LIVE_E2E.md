# Live AI-to-Playable-Project End-to-End Test

This opt-in path connects the real provider test to the production native Editor
queue consumer and the existing gameplay validation runner. It uses the exact
project and `approved.plan` produced by the provider test; it does not replace
that handoff with a fixture.

## Requirements

- Windows x64 build of AIGE.
- Python orchestrator dependencies installed (same environment used by the
  Orchestrator Tests workflow).
- An OpenAI API key available as an environment variable. Do not commit or
  print the key.
- The native targets `aige_editor_approved_plan_handoff_tests.exe` and
  `aige_project_validation_runner.exe` built from the same checkout.

## Build the native executables

From the repository root in a Visual Studio 2026 Developer PowerShell:

```powershell
cmake -S engine -B engine/build -G "Visual Studio 18 2026" -A x64
cmake --build engine/build --config Release --target aige_editor_approved_plan_handoff_tests aige_project_validation_runner --parallel 4
```

Expected executable paths:

- `engine/build/Release/aige_editor_approved_plan_handoff_tests.exe`
- `engine/build/Release/aige_project_validation_runner.exe`

## Run the complete live test

Set the opt-in variables only in the local test shell:

```powershell
$env:OPENAI_API_KEY = "YOUR_KEY"
$env:AIGE_RUN_LIVE_PROVIDER_TESTS = "1"
$env:AIGE_RUN_LIVE_EDITOR_E2E = "1"
$env:AIGE_EDITOR_HANDOFF_TEST_EXE = (Resolve-Path "engine/build/Release/aige_editor_approved_plan_handoff_tests.exe").Path
$env:AIGE_PROJECT_VALIDATION_RUNNER_EXE = (Resolve-Path "engine/build/Release/aige_project_validation_runner.exe").Path
python -m pytest orchestrator/tests/test_api.py -k live -q
```

The test asks the provider for a constrained survival-game vertical slice,
validates the returned plan and generated Player controller, approves it, and
writes the native handoff. The Editor harness then opens that same project,
consumes its actual `approved.plan`, checks the Player and success receipt, and
confirms the saved scene can be reopened. Finally, the gameplay runner checks
the saved project, including its assets, Lua startup, dynamic Player physics,
WASD movement, camera follow, and a complete jump/landing cycle.

The provider call is opt-in and may incur API charges. Keep the key in the
environment; never put it in source control, test output, or a chat message.

## What this proves — and what it does not

A passing live run proves this specific generated project passed the provider →
approval → native Editor handoff → scene persistence → automated Lua/physics
gameplay path.

It does not prove visual quality, artistic asset quality, SDL/ImGui rendering,
multiplayer, or every possible natural-language prompt. The separate graphical
smoke test still requires a Windows machine with a working OpenGL 3.3 driver;
hosted CI may report it as skipped when that capability is unavailable.
