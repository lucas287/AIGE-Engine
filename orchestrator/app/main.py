from datetime import datetime, timezone
from pathlib import Path
import json
import os
import re
from uuid import uuid4

from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field
from typing import Literal

from .providers import ProviderError, generate_actions
from .patches import router as patches_router
from .build_runner import router as build_runner_router
from .build_analysis import router as build_analysis_router

app = FastAPI(title="AIGE Orchestrator", version="0.3.0")
app.include_router(patches_router)
app.include_router(build_runner_router)
app.include_router(build_analysis_router)
BASE = Path(__file__).resolve().parents[2]
WORKSPACE = Path(os.getenv("AIGE_WORKSPACE", str(BASE / "projects"))).resolve()
TASKS = BASE / "tasks"
AUDIT = BASE / "audit.jsonl"
WORKSPACE.mkdir(parents=True, exist_ok=True)
TASKS.mkdir(parents=True, exist_ok=True)

IGNORED_DIRS = {".git", "build", "node_modules", ".venv", "__pycache__"}
ALLOWED_CONTEXT_SUFFIXES = {".aige", ".scene", ".lua", ".obj", ".mtl", ".png", ".jpg", ".jpeg", ".cpp", ".hpp", ".h", ".json", ".md", ".txt"}

class PlannedAction(BaseModel):
    type: Literal["create_scene", "create_entity", "set_transform", "set_material", "set_mesh", "set_physics", "set_camera", "set_directional_light", "attach_lua_script", "create_lua_script"]
    name: str | None = Field(default=None, min_length=1, max_length=80)
    entity_id: str | None = Field(default=None, min_length=1, max_length=80)
    position: list[float] | None = None
    rotation: list[float] | None = None
    scale: list[float] | None = None
    base_color: list[float] | None = None
    roughness: float | None = None
    metallic: float | None = None
    script_path: str | None = Field(default=None, max_length=240)
    asset_path: str | None = Field(default=None, max_length=240)
    script_content: str | None = Field(default=None, max_length=16384)
    fov_degrees: float | None = None
    near_plane: float | None = None
    far_plane: float | None = None
    primary: bool | None = None
    light_color: list[float] | None = None
    intensity: float | None = None
    half_extents: list[float] | None = None
    mass: float | None = None
    restitution: float | None = None
    use_gravity: bool | None = None
    is_static: bool | None = None
    model_config = {"extra": "forbid"}

class PlanRequest(BaseModel):
    actions: list[PlannedAction] = Field(min_length=1, max_length=100)
    provider: Literal["mock", "openai"] = "mock"

class GeneratePlanRequest(BaseModel):
    provider: Literal["mock", "openai"] = "mock"

class ApprovalRequest(BaseModel):
    confirm: bool = False

class TaskRequest(BaseModel):
    project: str = Field(min_length=1, max_length=64, pattern=r"^[a-zA-Z0-9_-]+$")
    instruction: str = Field(min_length=1, max_length=8000)
    editor_scene: str | None = Field(default=None, max_length=49152)

def project_path(name: str) -> Path:
    path = (WORKSPACE / name).resolve()
    if path == WORKSPACE or WORKSPACE not in path.parents:
        raise HTTPException(status_code=400, detail="Invalid project path")
    return path

CONTEXT_TEXT_SUFFIXES = {".aige", ".scene", ".lua", ".mtl", ".cpp", ".hpp", ".h", ".json", ".md", ".txt"}
CONTEXT_MAX_FILES = 30
CONTEXT_MAX_FILE_BYTES = 16384
CONTEXT_MAX_TOTAL_BYTES = 65536


def context_priority(relative_path: str) -> tuple[int, str]:
    """Lower scores are more useful to understand a game's current structure."""
    path = Path(relative_path)
    parts = [part.lower() for part in path.parts]
    name = path.name.lower()
    suffix = path.suffix.lower()
    if suffix in {".aige", ".scene"} or name in {"project.json", "project.aige", "manifest.json"}:
        score = 0
    elif suffix == ".lua" or "scripts" in parts:
        score = 1
    elif suffix == ".json" or "assets" in parts:
        score = 2
    elif suffix in {".md", ".txt"}:
        score = 3
    else:
        score = 4
    return score, relative_path.lower()


SECRET_ASSIGNMENT_RE = re.compile(
    r'(?im)(["\']?(?:api[_-]?key|access[_-]?token|refresh[_-]?token|client[_-]?secret|password|passwd|secret|authorization|private[_-]?key)["\']?\s*[:=]\s*)("[^"]*"|\'[^\']*\'|[^,\r\n}]+)',
)
BEARER_TOKEN_RE = re.compile(r"(?i)(Bearer\s+)[A-Za-z0-9._~+/-]+=*")


def redact_context_secrets(content: str) -> tuple[str, bool]:
    """Redact common credential assignments before project text reaches an AI provider."""
    redacted, bearer_count = BEARER_TOKEN_RE.subn(r"\1[REDACTED]", content)
    redacted, assignment_count = SECRET_ASSIGNMENT_RE.subn(r'\1"[REDACTED]"', redacted)
    return redacted, bool(assignment_count or bearer_count)



def collect_project_context(root: Path) -> tuple[list[dict], dict]:
    """Collect bounded, prioritized text context without following paths outside the project."""
    candidates = []
    skipped = {"unsupported": 0, "oversized": 0, "outside_project": 0, "unreadable": 0, "budget": 0, "symlink": 0}
    redacted_files = 0
    for current, dirs, names in os.walk(root, followlinks=False):
        symlink_dirs = [directory for directory in dirs if (Path(current) / directory).is_symlink()]
        skipped["symlink"] += len(symlink_dirs)
        dirs[:] = sorted(
            directory for directory in dirs
            if directory not in IGNORED_DIRS
            and not (Path(current) / directory).is_symlink()
        )
        for name in names:
            candidate = Path(current) / name
            if candidate.is_symlink():
                skipped["symlink"] += 1
                continue
            if candidate.suffix.lower() not in CONTEXT_TEXT_SUFFIXES:
                skipped["unsupported"] += 1
                continue
            try:
                resolved = candidate.resolve(strict=True)
                if root not in resolved.parents or not resolved.is_file():
                    skipped["outside_project"] += 1
                    continue
                size = resolved.stat().st_size
            except (OSError, ValueError):
                skipped["unreadable"] += 1
                continue
            if size > CONTEXT_MAX_FILE_BYTES:
                skipped["oversized"] += 1
                continue
            relative = candidate.relative_to(root).as_posix()
            candidates.append((context_priority(relative), relative, resolved, size))

    candidates.sort(key=lambda item: item[0])
    context = []
    total_bytes = 0
    for _, relative, resolved, size in candidates:
        if len(context) >= CONTEXT_MAX_FILES or total_bytes + size > CONTEXT_MAX_TOTAL_BYTES:
            skipped["budget"] += 1
            continue
        try:
            content = resolved.read_text(encoding="utf-8")
        except (OSError, UnicodeError):
            skipped["unreadable"] += 1
            continue
        content, was_redacted = redact_context_secrets(content)
        redacted_files += int(was_redacted)
        context.append({"path": relative, "content": content})
        total_bytes += size

    report = {
        "included_files": [item["path"] for item in context],
        "included_count": len(context),
        "included_bytes": total_bytes,
        "redacted_files": redacted_files,
        "skipped": skipped,
        "limits": {
            "max_files": CONTEXT_MAX_FILES,
            "max_file_bytes": CONTEXT_MAX_FILE_BYTES,
            "max_total_bytes": CONTEXT_MAX_TOTAL_BYTES,
        },
    }
    return context, report


def summarize_scene_context(context: list[dict]) -> dict:
    """Build a bounded, structured inventory from saved AIGE scene v9 files."""
    import shlex

    scenes = []
    for item in context:
        if Path(item["path"]).suffix.lower() not in {".scene", ".aige"}:
            continue
        lines = item["content"].splitlines()
        if not lines:
            continue
        header = lines[0].split()
        if len(header) != 2 or header[0] != "AIGE_SCENE" or header[1] != "9":
            continue
        try:
            header_values = lines[1].split()
            if len(header_values) != 2:
                raise ValueError("invalid scene header")
            next_entity_id, declared_count = (int(value) for value in header_values)
            if next_entity_id <= 0 or declared_count < 0:
                raise ValueError("invalid scene counters")
        except (IndexError, ValueError):
            continue

        entities = []
        seen_entity_ids = set()
        malformed = 0
        for line in lines[2:]:
            if len(entities) >= 200:
                break
            try:
                fields = shlex.split(line, posix=True)
                if len(fields) < 13:
                    raise ValueError("incomplete entity record")
                entity_id = int(fields[0])
                name = fields[1]
                transform = [float(value) for value in fields[2:11]]
                if (entity_id <= 0 or entity_id >= next_entity_id or
                        entity_id in seen_entity_ids or not name or len(name) > 80):
                    raise ValueError("invalid or duplicate entity identity")
                if not all(__import__("math").isfinite(value) for value in transform):
                    raise ValueError("non-finite transform")
                mesh_path = fields[11]
                cursor = 12

                def component_size(flag_index: int, payload_size: int):
                    flag = int(fields[flag_index])
                    if flag not in (0, 1):
                        raise ValueError("invalid component flag")
                    return flag, flag_index + 1 + (payload_size if flag else 0)

                material, cursor = component_size(cursor, 6)
                physics, cursor = component_size(cursor, 13)
                script, cursor = component_size(cursor, 2)
                camera, cursor = component_size(cursor, 4)
                light, cursor = component_size(cursor, 4)
                if cursor != len(fields):
                    raise ValueError("unexpected entity record fields")

                seen_entity_ids.add(entity_id)
                entities.append({
                    "id": entity_id,
                    "name": name,
                    "position": transform[0:3],
                    "rotation": transform[3:6],
                    "scale": transform[6:9],
                    "mesh": mesh_path or None,
                    "components": {
                        "material": bool(material),
                        "physics": bool(physics),
                        "lua_script": bool(script),
                        "camera": bool(camera),
                        "directional_light": bool(light),
                    },
                })
            except (ValueError, IndexError, TypeError):
                malformed += 1

        scenes.append({
            "path": item["path"],
            "format_version": 9,
            "next_entity_id": next_entity_id,
            "declared_entities": declared_count,
            "summarized_entities": len(entities),
            "truncated": declared_count > len(entities),
            "malformed_records": malformed,
            "entities": entities,
        })

    return {"scene_count": len(scenes), "scenes": scenes}


def add_scene_inventory_context(context: list[dict], report: dict) -> None:
    """Append a small structured scene inventory for the planner, if available."""
    inventory = summarize_scene_context(context)
    if not inventory["scene_count"]:
        report["scene_inventory"] = {"scene_count": 0, "summarized_entities": 0}
        return
    content = json.dumps(inventory, ensure_ascii=False, separators=(",", ":"))
    encoded_size = len(content.encode("utf-8"))
    if encoded_size > 16000:
        report["scene_inventory"] = {
            "scene_count": inventory["scene_count"],
            "summarized_entities": sum(scene["summarized_entities"] for scene in inventory["scenes"]),
            "included": False,
            "reason": "summary_size_limit",
        }
        return
    context.append({"path": "[AIGE_STRUCTURED_SCENE_INVENTORY]", "content": content})
    report["scene_inventory"] = {
        "scene_count": inventory["scene_count"],
        "summarized_entities": sum(scene["summarized_entities"] for scene in inventory["scenes"]),
        "included": True,
        "bytes": encoded_size,
    }



def validate_action(action: PlannedAction) -> dict:
    """Apply the same domain rules to human-submitted and model-generated plans."""
    item = action.model_dump(exclude_none=True)
    if action.type in {"create_scene", "create_entity"} and not action.name:
        raise ValueError(f"{action.type} requires name")

    def finite_vector(values, label, low=None, high=None):
        import math
        if values is None:
            return
        if len(values) != 3 or any(not math.isfinite(value) for value in values):
            raise ValueError(f"{label} must contain 3 finite numbers")
        if low is not None and any(value < low for value in values):
            raise ValueError(f"{label} values are below the supported range")
        if high is not None and any(value > high for value in values):
            raise ValueError(f"{label} values are above the supported range")

    def safe_relative_file(value: str, suffix: str, label: str):
        path = Path(value)
        if (not value or path.is_absolute() or ".." in path.parts or "." in path.parts
                or "\\" in value or ":" in value or path.suffix.lower() != suffix):
            raise ValueError(f"{label} must be a safe relative {suffix} path")

    if action.type == "set_transform":
        if not action.entity_id or all(value is None for value in
                (action.position, action.rotation, action.scale)):
            raise ValueError("set_transform requires entity_id and a transform")
        for vector in (action.position, action.rotation, action.scale):
            finite_vector(vector, "Transform vector", -100000, 100000)
        if action.scale is not None and any(value <= 0 for value in action.scale):
            raise ValueError("Scale values must be positive")

    if action.type == "set_physics":
        if (not action.entity_id or action.half_extents is None or
                action.mass is None or action.restitution is None or
                action.use_gravity is None or action.is_static is None):
            raise ValueError("set_physics requires entity_id, half_extents, mass, restitution, use_gravity, and is_static")
        finite_vector(action.half_extents, "Physics half_extents", 0.05, 1000.0)
        import math
        if (not math.isfinite(action.mass) or not 0.05 <= action.mass <= 10000.0 or
                not math.isfinite(action.restitution) or not 0.0 <= action.restitution <= 1.0):
            raise ValueError("Physics values are outside supported ranges")

    if action.type == "set_camera":
        import math
        if (not action.entity_id or action.fov_degrees is None or
                action.near_plane is None or action.far_plane is None or action.primary is None):
            raise ValueError("set_camera requires entity_id, fov_degrees, near_plane, far_plane, and primary")
        if (not all(math.isfinite(v) for v in (action.fov_degrees, action.near_plane, action.far_plane)) or
                not 1.0 <= action.fov_degrees <= 179.0 or
                not 0.001 <= action.near_plane <= 999999.0 or
                not action.near_plane < action.far_plane <= 100000.0):
            raise ValueError("Camera values are outside supported ranges")

    if action.type == "set_directional_light":
        import math
        if not action.entity_id or action.light_color is None or action.intensity is None:
            raise ValueError("set_directional_light requires entity_id, RGB light_color, and intensity")
        finite_vector(action.light_color, "Directional light color", 0.0, 1.0)
        if not math.isfinite(action.intensity) or not 0.0 <= action.intensity <= 100.0:
            raise ValueError("Directional light values are outside supported ranges")

    if action.type == "set_mesh":
        if not action.entity_id or not action.asset_path:
            raise ValueError("set_mesh requires entity_id and asset_path")
        safe_relative_file(action.asset_path, ".obj", "Mesh path")

    if action.type == "set_material":
        import math
        if not action.entity_id or action.base_color is None:
            raise ValueError("set_material requires entity_id and RGB base_color")
        finite_vector(action.base_color, "Material RGB", 0.0, 1.0)
        if action.roughness is not None and (not math.isfinite(action.roughness) or not 0.04 <= action.roughness <= 1.0):
            raise ValueError("Material roughness must be between 0.04 and 1")
        if action.metallic is not None and (not math.isfinite(action.metallic) or not 0.0 <= action.metallic <= 1.0):
            raise ValueError("Material metallic must be between 0 and 1")

    if action.type == "attach_lua_script":
        if not action.entity_id or not action.script_path:
            raise ValueError("attach_lua_script requires entity_id and script_path")
        safe_relative_file(action.script_path, ".lua", "Script path")

    if action.type == "create_lua_script":
        if not action.entity_id or not action.script_path or not action.script_content:
            raise ValueError("create_lua_script requires entity_id, script_path, and script_content")
        safe_relative_file(action.script_path, ".lua", "Generated script path")
        if (chr(0) in action.script_content or not action.script_content.strip()
                or len(action.script_content.encode("utf-8")) > 16384):
            raise ValueError("Generated Lua source must be non-empty text up to 16 KB")
    return item


def audit(event: dict):
    AUDIT.parent.mkdir(parents=True, exist_ok=True)
    record = {"time": datetime.now(timezone.utc).isoformat(), **event}
    with AUDIT.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record, ensure_ascii=False) + "\n")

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
    for current, dirs, names in os.walk(root, followlinks=False):
        dirs[:] = sorted(
            d for d in dirs
            if d not in IGNORED_DIRS and not (Path(current) / d).is_symlink()
        )
        for name in sorted(names):
            candidate = Path(current) / name
            if candidate.is_symlink() or candidate.suffix.lower() not in ALLOWED_CONTEXT_SUFFIXES:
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
    editor_scene_context = None
    if request.editor_scene is not None:
        candidate = {"path": "[AIGE_LIVE_EDITOR_SCENE].scene", "content": request.editor_scene}
        inventory = summarize_scene_context([candidate])
        if inventory["scene_count"] != 1:
            raise HTTPException(status_code=422, detail="Invalid live editor scene snapshot")
        parsed_scene = inventory["scenes"][0]
        declared = parsed_scene["declared_entities"]
        summarized = parsed_scene["summarized_entities"]
        expected_rows = min(declared, 200)
        if (parsed_scene["malformed_records"] != 0 or
                summarized != expected_rows or summarized > 200):
            raise HTTPException(status_code=422, detail="Invalid live editor scene snapshot")
        editor_scene_context = candidate

    task = {
        "task_id": task_id,
        "project": request.project,
        "instruction": request.instruction.strip(),
        "editor_scene_context": editor_scene_context,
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
    task = read_task(task_id)
    if task.get("status") == "approved":
        root = project_path(task["project"])
        result_path = root / ".aige" / "ai" / "last_result.txt"
        try:
            resolved_result = result_path.resolve(strict=True)
            if root not in resolved_result.parents or not resolved_result.is_file():
                return task
            lines = resolved_result.read_text(encoding="utf-8").splitlines()
        except (OSError, UnicodeError, ValueError):
            return task
        if len(lines) != 4 or lines[0] != "AIGE_RESULT_V1" or lines[1] != task_id or lines[2] != "applied":
            return task
        try:
            applied_count = int(lines[3])
        except ValueError:
            return task
        if not 1 <= applied_count <= 100 or applied_count != task.get("editor_action_count"):
            return task
        now = datetime.now(timezone.utc).isoformat()
        task["status"] = "applied"
        task["applied_at"] = now
        task["updated_at"] = now
        task["applied_action_count"] = applied_count
        task["note"] = "AIGE confirmed that the approved actions were applied to the project scene."
        task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
        audit({"event": "plan_applied", "task_id": task_id, "action_count": applied_count})
    return task

@app.post("/api/tasks/{task_id}/plan")
def propose_plan(task_id: str, request: PlanRequest):
    task = read_task(task_id)
    try:
        validated = [validate_action(action) for action in request.actions]
    except ValueError as exc:
        raise HTTPException(status_code=422, detail=str(exc)) from exc
    task["plan"] = validated
    task["provider"] = request.provider
    task["status"] = "planned"
    task["updated_at"] = datetime.now(timezone.utc).isoformat()
    task["note"] = "Validated proposal only. Actions have not been executed."
    TASKS.mkdir(parents=True, exist_ok=True)
    task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
    audit({"event": "plan_proposed", "task_id": task_id, "action_count": len(validated), "provider": request.provider})
    return task


@app.post("/api/tasks/{task_id}/generate-plan")
def generate_plan(task_id: str, request: GeneratePlanRequest):
    task = read_task(task_id)
    root = project_path(task["project"])
    context, context_report = collect_project_context(root)
    live_scene = task.get("editor_scene_context")
    if isinstance(live_scene, dict) and live_scene.get("path") == "[AIGE_LIVE_EDITOR_SCENE].scene":
        context.append(live_scene)
        context_report["live_editor_scene"] = {
            "included": True,
            "path": live_scene["path"],
            "bytes": len(live_scene["content"].encode("utf-8")),
        }
    else:
        context_report["live_editor_scene"] = {"included": False}
    add_scene_inventory_context(context, context_report)
    try:
        proposed = generate_actions(task["instruction"], context, request.provider)
        if not isinstance(proposed, list) or not 1 <= len(proposed) <= 100:
            raise ValueError("The provider returned an invalid action count")
        validated = [
            validate_action(PlannedAction.model_validate(item))
            for item in proposed
        ]
    except ProviderError as exc:
        raise HTTPException(status_code=503,detail=str(exc)) from exc
    except (ValueError,TypeError) as exc:
        raise HTTPException(status_code=502,detail=f"Provider returned an invalid plan: {exc}") from exc
    task["plan"]=validated
    task["context_report"] = context_report
    task["provider"]=request.provider
    task["status"]="planned"
    task["updated_at"]=datetime.now(timezone.utc).isoformat()
    task["note"]="AI-generated proposal validated and saved. Actions have not been executed. Context report is attached."
    TASKS.mkdir(parents=True,exist_ok=True)
    task_path(task_id).write_text(json.dumps(task,ensure_ascii=False,indent=2),encoding="utf-8")
    audit({"event":"plan_generated","task_id":task_id,"action_count":len(validated),"provider":request.provider})
    return task

@app.get("/api/policy")
def policy():
    return {
        "autonomy": "bounded",
        "allowed": ["read_bounded_project_context", "propose_typed_editor_actions", "propose_bounded_file_diff", "preview_fixed_cmake_build_and_ctest"],
        "approval_required": ["apply_editor_plan", "apply_file_patch", "run_fixed_cmake_build_and_ctest", "create_new_lua_script", "delete_project", "install_dependency", "change_credentials", "publish_build"],
        "shell_access": "disabled",
        "task_execution": "bounded_editor_handoff_and_human_approved_build_test",
        "not_implemented": ["automatic_failure_repair"]
    }


@app.post("/api/tasks/{task_id}/approve")
def approve_plan(task_id: str, request: ApprovalRequest):
    """Approve a bounded editor plan and publish a one-shot local handoff file."""
    if request.confirm is not True:
        raise HTTPException(status_code=400, detail="Explicit confirmation is required")
    task = read_task(task_id)
    if task.get("status") != "planned" or not task.get("plan"):
        raise HTTPException(status_code=409, detail="Only a non-empty planned task can be approved")

    # Scene labels remain planning metadata; supported editor actions are serialized below.
    editor_actions = []
    for action in task["plan"]:
        action_type = action.get("type")
        if action_type == "create_scene":
            continue
        if action_type == "create_entity":
            name = action.get("name", "")
            if (not isinstance(name, str) or not name or len(name) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in name)):
                raise HTTPException(status_code=422, detail="Entity name contains unsupported characters")
            editor_actions.append(("CREATE_ENTITY", name))
        elif action_type == "set_mesh":
            target = action.get("entity_id", "")
            mesh_path = action.get("asset_path", "")
            relative = Path(mesh_path) if isinstance(mesh_path, str) else Path("/")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Mesh target must be an entity name")
            if (not isinstance(mesh_path, str) or not mesh_path or len(mesh_path) > 240 or
                    relative.is_absolute() or ".." in relative.parts or "." in relative.parts or
                    "\\" in mesh_path or ":" in mesh_path or relative.suffix.lower() != ".obj"):
                raise HTTPException(status_code=422, detail="Mesh path must be a relative .obj path inside Assets")
            editor_actions.append(("SET_MESH", target, mesh_path))
        elif action_type == "set_material":
            target = action.get("entity_id", "")
            color = action.get("base_color")
            roughness = action.get("roughness", 0.5)
            metallic = action.get("metallic", 0.0)
            if not isinstance(target, str) or not target or len(target) > 80:
                raise HTTPException(status_code=422, detail="Material target must be an entity name")
            if (not isinstance(color, list) or len(color) != 3 or
                any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or not 0 <= v <= 1 for v in color) or
                not isinstance(roughness, (int, float)) or not 0.04 <= roughness <= 1 or
                not isinstance(metallic, (int, float)) or not 0 <= metallic <= 1):
                raise HTTPException(status_code=422, detail="Material values are outside supported ranges")
            editor_actions.append(("SET_MATERIAL", target, *(str(v) for v in color), str(roughness), str(metallic)))
        elif action_type == "set_physics":
            target = action.get("entity_id", "")
            extents = action.get("half_extents")
            mass = action.get("mass")
            restitution = action.get("restitution")
            use_gravity = action.get("use_gravity")
            is_static = action.get("is_static")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Physics target must be an entity name")
            if (not isinstance(extents, list) or len(extents) != 3 or
                    any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or not 0.05 <= v <= 1000.0 for v in extents) or
                    not isinstance(mass, (int, float)) or not __import__("math").isfinite(mass) or not 0.05 <= mass <= 10000.0 or
                    not isinstance(restitution, (int, float)) or not __import__("math").isfinite(restitution) or not 0.0 <= restitution <= 1.0 or
                    not isinstance(use_gravity, bool) or not isinstance(is_static, bool)):
                raise HTTPException(status_code=422, detail="Physics values are outside supported ranges")
            editor_actions.append(("SET_PHYSICS", target, str(mass), str(restitution),
                                   "1" if use_gravity else "0", "1" if is_static else "0",
                                   *(str(v) for v in extents)))
        elif action_type == "set_camera":
            target = action.get("entity_id", "")
            fov = action.get("fov_degrees")
            near_plane = action.get("near_plane")
            far_plane = action.get("far_plane")
            primary = action.get("primary")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Camera target must be an entity name")
            if (not isinstance(fov, (int, float)) or not __import__("math").isfinite(fov) or
                    not 1.0 <= fov <= 179.0 or
                    not isinstance(near_plane, (int, float)) or not __import__("math").isfinite(near_plane) or
                    not 0.001 <= near_plane <= 999999.0 or
                    not isinstance(far_plane, (int, float)) or not __import__("math").isfinite(far_plane) or
                    not near_plane < far_plane <= 100000.0 or
                    not isinstance(primary, bool)):
                raise HTTPException(status_code=422, detail="Camera values are outside supported ranges")
            editor_actions.append(("SET_CAMERA", target, str(fov), str(near_plane),
                                   str(far_plane), "1" if primary else "0"))
        elif action_type == "set_directional_light":
            target = action.get("entity_id", "")
            color = action.get("light_color")
            intensity = action.get("intensity")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Directional light target must be an entity name")
            if (not isinstance(color, list) or len(color) != 3 or
                    any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or not 0 <= v <= 1 for v in color) or
                    not isinstance(intensity, (int, float)) or not __import__("math").isfinite(intensity) or not 0 <= intensity <= 100):
                raise HTTPException(status_code=422, detail="Directional light values are outside supported ranges")
            editor_actions.append(("SET_DIRECTIONAL_LIGHT", target,
                                   *(str(v) for v in color), str(intensity)))
        elif action_type == "set_transform":
            target = action.get("entity_id", "")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Transform target must be an entity name")
            vectors = []
            for key in ("position", "rotation", "scale"):
                vector = action.get(key)
                if vector is not None and (len(vector) != 3 or any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or abs(v) > 100000 for v in vector)):
                    raise HTTPException(status_code=422, detail="Transform vectors must contain 3 finite bounded numbers")
                vectors.extend([str(v) for v in vector] if vector is not None else ["", "", ""])
            if action.get("scale") is not None and any(v <= 0 for v in action["scale"]):
                raise HTTPException(status_code=422, detail="Scale values must be positive")
            if all(value == "" for value in vectors):
                raise HTTPException(status_code=422, detail="Transform must change at least one vector")
            editor_actions.append(("SET_TRANSFORM", target, *vectors))
        elif action_type in {"attach_lua_script", "create_lua_script"}:
            target = action.get("entity_id", "")
            script_path = action.get("script_path", "")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Script target must be an entity name")
            script = Path(script_path)
            if (not isinstance(script_path, str) or not script_path or len(script_path) > 240 or
                    script.is_absolute() or ".." in script.parts or "." in script.parts or
                    "\\" in script_path or ":" in script_path or script.suffix.lower() != ".lua"):
                raise HTTPException(status_code=422, detail="Script path must be a relative .lua path inside Assets")
            if action_type == "create_lua_script":
                content = action.get("script_content")
                if not isinstance(content, str) or not content.strip() or len(content.encode("utf-8")) > 16384 or chr(0) in content:
                    raise HTTPException(status_code=422, detail="Generated Lua source must be non-empty text up to 16 KB")
                editor_actions.append(("CREATE_LUA_SCRIPT", target, script_path, content))
            else:
                editor_actions.append(("ATTACH_LUA_SCRIPT", target, script_path))
        else:
            raise HTTPException(status_code=422, detail=f"Editor bridge does not support action type: {action_type}")

    if not editor_actions:
        raise HTTPException(status_code=422, detail="Approved plan contains no supported editor actions")

    root = project_path(task["project"])
    aige_dir = root / ".aige"
    resolved_aige_dir = aige_dir.resolve()
    if root not in resolved_aige_dir.parents:
        raise HTTPException(status_code=400, detail="AI handoff directory escapes the project")
    aige_dir.mkdir(parents=True, exist_ok=True)
    ai_dir = aige_dir / "ai"
    resolved_ai_dir = ai_dir.resolve()
    if root not in resolved_ai_dir.parents:
        raise HTTPException(status_code=400, detail="AI handoff directory escapes the project")
    ai_dir.mkdir(parents=True, exist_ok=True)
    resolved_ai_dir = ai_dir.resolve()
    if root not in resolved_ai_dir.parents:
        raise HTTPException(status_code=400, detail="AI handoff directory escapes the project")
    plan_file = resolved_ai_dir / "approved.plan"
    if plan_file.exists():
        raise HTTPException(status_code=409, detail="An approved plan is already waiting for the editor")

    generated_files = []
    for action in editor_actions:
        if action[0] != "CREATE_LUA_SCRIPT":
            continue
        _, _target, script_path, content = action
        assets_root = (root / "Assets").resolve()
        if root not in assets_root.parents:
            raise HTTPException(status_code=400, detail="Assets directory escapes the project")
        target_path = assets_root.joinpath(*Path(script_path).parts)
        resolved_parent = target_path.parent.resolve()
        if assets_root != resolved_parent and assets_root not in resolved_parent.parents:
            raise HTTPException(status_code=422, detail="Generated script path escapes Assets")
        final_path = resolved_parent / target_path.name
        if final_path.exists():
            raise HTTPException(status_code=409, detail=f"Refusing to overwrite existing script: {script_path}")
        generated_files.append((final_path, content))

    lines = ["AIGE_APPROVED_PLAN_V1", task_id, str(len(editor_actions))]
    for action in editor_actions:
        if action[0] == "CREATE_LUA_SCRIPT":
            _, target, script_path, _content = action
            lines.append("\t".join(("ATTACH_LUA_SCRIPT", target, script_path)))
        else:
            lines.append("\t".join(action))
    payload = "\n".join(lines) + "\n"
    temporary_file = resolved_ai_dir / f"{task_id}.tmp"
    created_files = []
    try:
        for final_path, content in generated_files:
            final_path.parent.mkdir(parents=True, exist_ok=True)
            # Exclusive creation is atomic: a concurrent or pre-existing file is never overwritten.
            with final_path.open("x", encoding="utf-8", newline="") as handle:
                created_files.append(final_path)
                handle.write(content)
        temporary_file.write_text(payload, encoding="utf-8")
        os.replace(temporary_file, plan_file)
    except Exception as exc:
        temporary_file.unlink(missing_ok=True)
        for created_path in created_files:
            created_path.unlink(missing_ok=True)
        if isinstance(exc, HTTPException):
            raise
        raise HTTPException(status_code=500, detail="Could not publish approved plan and generated scripts") from exc

    now = datetime.now(timezone.utc).isoformat()
    task["status"] = "approved"
    task["approved_at"] = now
    task["updated_at"] = now
    task["editor_action_count"] = len(editor_actions)
    task["note"] = "Human-approved plan published to the local editor bridge. Waiting for AIGE to apply it."
    task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
    audit({"event": "plan_approved", "task_id": task_id, "action_count": len(editor_actions)})
    return task
