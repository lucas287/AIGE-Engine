# AIGE Orchestrator

The orchestrator is the local AI planning service for AIGE. It proposes bounded editor actions; a person must explicitly approve a plan before it is handed to the editor.

## Requirements

- Python 3.10+
- AIGE built and running on the same computer
- An OpenAI API key only if you want AI-generated plans (the mock provider works without a key)

## Configure the workspace

The service and editor must see the same project files on the same machine.

1. Copy `.env.example` to `.env`.
2. Set `AIGE_WORKSPACE` to the **absolute path of the folder that contains your AIGE projects**. For example, if your project is `C:\\AIGEProjects\\MeuJogo`, set the workspace to `C:\\AIGEProjects`.
3. If using OpenAI, set `OPENAI_API_KEY` in `.env`. Never commit this file or share the key.
4. Open that same project folder in the AIGE editor.

## Start on Windows

From a terminal in the `orchestrator` folder:

```powershell
py -m venv .venv
.venv\\Scripts\\Activate.ps1
py -m pip install -r requirements.txt
Copy-Item .env.example .env
# Edit .env and set AIGE_WORKSPACE (and OPENAI_API_KEY if needed)
py -m uvicorn app.main:app --host 127.0.0.1 --port 8765
```

The service listens only on localhost by default. Check `http://127.0.0.1:8765/health`.

## First safe test

1. Create/open a project in AIGE and make sure the orchestrator workspace points to its parent folder.
2. Create a task with `POST /api/tasks`, supplying the project folder name and a short instruction.
3. Generate a proposal with `POST /api/tasks/{task_id}/generate-plan` and provider `mock` first.
4. Inspect the returned plan. Approval is a separate, explicit request: `POST /api/tasks/{task_id}/approve` with `{"confirm": true}`.
5. Keep the AIGE editor open with the project loaded. The current editor bridge polls for an approved plan and creates the requested entities in the scene.
6. Query `GET /api/tasks/{task_id}` again. When the editor writes a matching result receipt, the task changes from `approved` to `applied`.

## Current limitations

- The first editor bridge supports `create_entity` only. `create_scene` is planning metadata; transforms and Lua script attachment are rejected at approval until their editor bridge support is implemented.
- The bridge is local and file-based; the editor and service must share the same project filesystem.
- This is not yet a complete natural-language game creator or a public online service. Do not expose the local API to the internet.
- No arbitrary shell or terminal execution is provided.
