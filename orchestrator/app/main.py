from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field
from pathlib import Path
from datetime import datetime, timezone
import os, json

app = FastAPI(title="AIGE Orchestrator", version="0.2.0")
BASE = Path(__file__).resolve().parents[2]
WORKSPACE = Path(os.getenv("AIGE_WORKSPACE", str(BASE / "projects"))).resolve()
WORKSPACE.mkdir(parents=True, exist_ok=True)
AUDIT = BASE / "audit.jsonl"

class TaskRequest(BaseModel):
    project: str = Field(min_length=1, max_length=64, pattern=r"^[a-zA-Z0-9_-]+$")
    instruction: str = Field(min_length=1, max_length=8000)

def project_path(name: str) -> Path:
    path = (WORKSPACE / name).resolve()
    if WORKSPACE not in path.parents:
        raise HTTPException(status_code=400, detail="Invalid project path")
    return path

def audit(event: dict):
    with AUDIT.open("a", encoding="utf-8") as f:
        f.write(json.dumps({"time": datetime.now(timezone.utc).isoformat(), **event}, ensure_ascii=False) + "\n")

@app.get("/health")
def health():
    return {"status": "ok", "service": "aige-orchestrator", "version": "0.2.0"}

@app.get("/api/projects")
def projects():
    return {"projects": [p.name for p in WORKSPACE.iterdir() if p.is_dir()]}

@app.post("/api/tasks")
def create_task(request: TaskRequest):
    root = project_path(request.project)
    root.mkdir(parents=True, exist_ok=True)
    task_id = f"task-{datetime.now(timezone.utc).strftime('%Y%m%d%H%M%S%f')}"
    audit({"event": "task_created", "task_id": task_id, "project": request.project})
    # Provider adapters and autonomous tool loop are intentionally not enabled yet.
    # Next milestone: adapters + patch-based file tools + allowlisted test runner.
    return {
        "task_id": task_id, "status": "planned",
        "project": request.project,
        "message": "Task registered. AI provider adapters and controlled execution are the next milestone."
    }

@app.get("/api/policy")
def policy():
    return {
        "autonomy": "bounded",
        "allowed": ["read_project_files", "propose_patch", "write_inside_project_workspace", "run_allowlisted_tests"],
        "approval_required": ["delete_project", "install_dependency", "change_credentials", "publish_build"],
        "shell_access": "disabled_by_default"
    }
