"""Snapshot-bound, preview-only proposals for safe native scene repairs."""
from datetime import datetime, timezone
from pathlib import Path, PurePosixPath
import hashlib
import json
import os
import re
from uuid import uuid4

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field

router = APIRouter()


class SceneRepairProposalRequest(BaseModel):
    scene_path: str = Field(min_length=1, max_length=240)
    finding_code: str = Field(min_length=1, max_length=80)
    entity_id: int = Field(ge=1)


def _safe_scene_file(root: Path, relative: str) -> Path:
    rel = PurePosixPath(relative)
    raw_parts = relative.split("/")
    if (not relative or "\\" in relative or "\x00" in relative or ":" in relative
            or relative.startswith("/") or any(part in ("", ".", "..") for part in raw_parts)
            or rel.is_absolute() or rel.suffix.lower() != ".aige"):
        raise HTTPException(status_code=422, detail="Only safe project-relative .aige paths are allowed")
    candidate = root
    for part in rel.parts:
        candidate = candidate / part
        if candidate.is_symlink():
            raise HTTPException(status_code=422, detail="Symbolic links are not allowed")
    try:
        resolved = candidate.resolve(strict=True)
    except OSError as exc:
        raise HTTPException(status_code=404, detail="Scene file not found") from exc
    if root not in resolved.parents or not resolved.is_file():
        raise HTTPException(status_code=422, detail="Scene path escapes the project")
    return resolved


def _proposal_path(main, proposal_id: str) -> Path:
    if not re.fullmatch(r"scene-repair-[a-f0-9]{32}", proposal_id):
        raise HTTPException(status_code=400, detail="Invalid scene repair id")
    return main.TASKS / "scene_repairs" / f"{proposal_id}.json"


@router.post("/api/projects/{project}/scene-repairs/propose")
def propose_scene_repair(project: str, request: SceneRepairProposalRequest):
    """Create a read-only repair proposal bound to the exact scene snapshot."""
    from . import main

    root = main.project_path(project)
    if not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    scene_file = _safe_scene_file(root, request.scene_path)
    try:
        if scene_file.stat().st_size > main.INSPECT_MAX_FILE_BYTES:
            raise HTTPException(status_code=413, detail="Scene exceeds the safe repair proposal size limit")
        raw = scene_file.read_bytes()
        if len(raw) > main.INSPECT_MAX_FILE_BYTES:
            raise HTTPException(status_code=413, detail="Scene exceeds the safe repair proposal size limit")
        content = raw.decode("utf-8")
    except HTTPException:
        raise
    except (OSError, UnicodeError) as exc:
        raise HTTPException(status_code=422, detail="Scene must be readable UTF-8 text") from exc

    summary = main.parse_aige_scene(content)
    if not summary.get("valid") or summary.get("entities_truncated"):
        raise HTTPException(status_code=422, detail="Scene must parse completely before proposing a repair")
    if not any(item.get("id") == request.entity_id for item in summary.get("entities", [])):
        raise HTTPException(status_code=404, detail="Entity not found in scene")

    files = [{"path": request.scene_path, "category": "scene",
              "size": len(raw), "content": content, "scene_summary": summary}]
    relationships = main.build_project_relationships(files)
    diagnosis = main.diagnose_project_structure(files, relationships)
    finding = next((item for item in diagnosis["findings"]
                    if item.get("path") == request.scene_path
                    and item.get("entity_id") == request.entity_id
                    and item.get("code") == request.finding_code), None)
    if finding is None:
        raise HTTPException(status_code=409, detail="Requested finding is not present in the current scene")
    preview = finding.get("repair_preview")
    if not isinstance(preview, dict) or preview.get("suggested") is None:
        raise HTTPException(status_code=422, detail="This finding has no safe, specific repair suggestion")
    if preview.get("automatic_application") is not False or preview.get("requires_user_approval") is not True:
        raise HTTPException(status_code=422, detail="Finding does not satisfy the manual-approval policy")

    proposal_id = f"scene-repair-{uuid4().hex}"
    record = {
        "proposal_id": proposal_id,
        "status": "proposed",
        "project": project,
        "scene_path": request.scene_path,
        "entity_id": request.entity_id,
        "finding_code": request.finding_code,
        "scene_version": summary.get("version"),
        "snapshot_sha256": hashlib.sha256(raw).hexdigest(),
        "component": preview.get("component"),
        "field": preview.get("field"),
        "current": preview.get("current"),
        "suggested": preview.get("suggested"),
        "reason": preview.get("reason"),
        "created_at": datetime.now(timezone.utc).isoformat(),
        "automatic_application": False,
        "requires_user_approval": True,
        "note": "Preview only. The scene has not been modified; approval and snapshot revalidation are not implemented yet."
    }
    destination = _proposal_path(main, proposal_id)
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_suffix(".tmp")
    temporary.write_text(json.dumps(record, ensure_ascii=False, indent=2), encoding="utf-8")
    os.replace(temporary, destination)
    main.audit({"event": "scene_repair_proposed", "project": project,
                "proposal_id": proposal_id, "scene_path": request.scene_path,
                "entity_id": request.entity_id, "finding_code": request.finding_code})
    return record


@router.get("/api/projects/{project}/scene-repairs/{proposal_id}")
def get_scene_repair_proposal(project: str, proposal_id: str):
    from . import main

    path = _proposal_path(main, proposal_id)
    if not path.is_file():
        raise HTTPException(status_code=404, detail="Scene repair proposal not found")
    try:
        record = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise HTTPException(status_code=500, detail="Scene repair proposal record is unreadable") from exc
    if not isinstance(record, dict) or record.get("project") != project:
        raise HTTPException(status_code=404, detail="Scene repair proposal not found")
    return record
