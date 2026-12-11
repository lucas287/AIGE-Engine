from datetime import datetime, timezone
from pathlib import Path
import json
import os
import re
from uuid import uuid4

from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field

app = FastAPI(title="AIGE Orchestrator", version="0.3.0")
BASE = Path(__file__).resolve().parents[2]
WORKSPACE = Path(os.getenv("AIGE_WORKSPACE", str(BASE / "projects"))).resolve()
TASKS = BASE / "tasks"
AUDIT = BASE / "audit.jsonl"
WORKSPACE.mkdir(parents=True, exist_ok=True)
TASKS.mkdir(parents=True, exist_ok=True)

IGNORED_DIRS = {".git", "build", "node_modules", ".venv", "__pycache__"}
ALLOWED_CONTEXT_SUFFIXES = {".aige", ".scene", ".lua", ".cpp", ".hpp", ".h", ".json", ".md", ".txt"}

class TaskRequest(BaseModel):
    project: str = Field(min_length=1, max_length=64, pattern=r"^[a-zA-Z0-9_-]+$")
    instruction: str = Field(min_length=1, max_length=8000)

def project_path(name: str) -> Path:
    path = (WORKSPACE / name).resolve()
    if path == WORKSPACE or WORKSPACE not in path.parents:
        raise HTTPException(status_code=400, detail="Invalid project path")
    return path

def audit(event: dict):
    AUDIT.parent.mkdir(parents=True, exist_ok=True)
    record = {"time": datetime.now(timezone.utc).isoformat(), **event}
    with AUDIT.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record, ensure_ascii=False) + "\\n")

def task_path(task_id: str) -> Path:
    if not re.fullmatch(r"task-[a-f0-9]{32}", task_id):
        raise HTTPException(status_code=400, detail="Invalid task id")
    return TASKS / f"{task_id}.json"

def read_task(task_id: str) -> dict:
    path = task_path(task_id)
    if not path.is_file():
        raise HTTPException(status_code=404, detail="Task not found")
    return json.loads(path.read_text(encoding="utf-8"))

@app.get("/health")
def health():
    return {"status": "ok", "service": "aige-orchestrator", "version": "0.3.0"}

@app.get("/api/projects")
def projects():
    return {"projects": sorted(p.name for p in WORKSPACE.iterdir() if p.is_dir())}

@app.get("/api/projects/{project}/context")
def project_context(project: str):
    root = project_path(project)
    if not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    files = []
    for current, dirs, names in os.walk(root):
        dirs[:] = sorted(d for d in dirs if d not in IGNORED_DIRS)
        for name in sorted(names):
            candidate = Path(current) / name
            if candidate.suffix.lower() not in ALLOWED_CONTEXT_SUFFIXES:
                continue
            try:
                relative = candidate.relative_to(root).as_posix()
                size = candidate.stat().st_size
            except (OSError, ValueError):
                continue
            files.append({"path": relative, "size": size})
            if len(files) >= 500:
                return {"project": project, "files": files, "truncated": True}
    return {"project": project, "files": files, "truncated": False}

@app.post("/api/tasks", status_code=202)
def create_task(request: TaskRequest):
    root = project_path(request.project)
    if not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    task_id = f"task-{uuid4().hex}"
    now = datetime.now(timezone.utc).isoformat()
    task = {
        "task_id": task_id,
        "project": request.project,
        "instruction": request.instruction.strip(),
        "status": "queued",
        "created_at": now,
        "updated_at": now,
        "plan": [],
        "provider": None,
        "note": "Queued for the planner. No model or file execution has run yet."
    }
    TASKS.mkdir(parents=True, exist_ok=True)
    task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
    audit({"event": "task_queued", "task_id": task_id, "project": request.project})
    return task

@app.get("/api/tasks/{task_id}")
def get_task(task_id: str):
    return read_task(task_id)

@app.get("/api/policy")
def policy():
    return {
        "autonomy": "bounded",
        "allowed": ["read_project_context", "propose_patch", "write_inside_project_workspace", "run_allowlisted_tests"],
        "approval_required": ["delete_project", "install_dependency", "change_credentials", "publish_build"],
        "shell_access": "disabled_by_default",
        "task_execution": "disabled_until_provider_and_patch_review_are_configured"
    }
