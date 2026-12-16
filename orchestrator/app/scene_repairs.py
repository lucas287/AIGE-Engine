"""Snapshot-bound, preview-only proposals for safe native scene repairs."""
from datetime import datetime, timezone
from pathlib import Path, PurePosixPath
import hashlib
import json
import math
import os
import re
import shlex
import stat
import tempfile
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
        "note": "Preview only. The scene has not been modified; explicit approval is required."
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


class SceneRepairApprovalRequest(BaseModel):
    confirm: bool = False


_SCALAR_REPAIR_FIELDS = {
    "invalid_dynamic_body_mass": ("Physics", "mass"),
    "physics_restitution_out_of_range": ("Physics", "restitution"),
    "camera_fov_out_of_range": ("Camera", "vertical_fov_degrees"),
    "camera_far_plane_too_large": ("Camera", "far_plane"),
}


def _scene_token_spans(line: str):
    spans = [(match.start(), match.end()) for match in
             re.finditer(r'"(?:\\.|[^"\\])*"|[^\s]+', line)]
    try:
        values = shlex.split(line, posix=True)
    except ValueError as exc:
        raise HTTPException(status_code=422, detail="Scene entity line has invalid quoting") from exc
    if len(values) != len(spans):
        raise HTTPException(status_code=422, detail="Scene entity tokenization is ambiguous")
    return values, spans


def _numeric_field_token_index(line: str, version: int, entity_id: int, field: str):
    values, _ = _scene_token_spans(line)
    if len(values) < 11 or int(values[0]) != entity_id:
        return None
    cursor = 11
    if version >= 3:
        cursor += 1  # mesh path
    if version >= 4:
        has_material = bool(int(values[cursor])); cursor += 1
        if has_material:
            cursor += 5 + (1 if version >= 5 else 0)
    if version >= 6:
        has_physics = bool(int(values[cursor])); cursor += 1
        if has_physics:
            if field == "mass":
                return cursor + 3
            if field == "restitution":
                return cursor + 4
            cursor += 3 + 1 + 1 + 3 + 1 + 1
            if version >= 8:
                cursor += 3
    if version >= 7:
        has_script = bool(int(values[cursor])); cursor += 1
        if has_script:
            cursor += 2
    if version >= 9:
        has_camera = bool(int(values[cursor])); cursor += 1
        if has_camera:
            if field == "vertical_fov_degrees":
                return cursor
            if field == "far_plane":
                return cursor + 2
            cursor += 4
        has_light = bool(int(values[cursor])); cursor += 1
        if has_light:
            cursor += 4
    return None


def _replace_scene_numeric_field(content: str, version: int, entity_id: int,
                                 field: str, expected_current: float, suggested: float) -> str:
    lines = content.splitlines(keepends=True)
    nonempty = [index for index, line in enumerate(lines) if line.strip()]
    for line_index in nonempty[2:]:
        line = lines[line_index]
        values, spans = _scene_token_spans(line)
        try:
            current_id = int(values[0])
        except (ValueError, IndexError):
            continue
        if current_id != entity_id:
            continue
        token_index = _numeric_field_token_index(line, version, entity_id, field)
        if token_index is None or token_index >= len(spans):
            raise HTTPException(status_code=422, detail="Requested scene field is not present")
        try:
            current = float(values[token_index])
        except (ValueError, IndexError) as exc:
            raise HTTPException(status_code=422, detail="Scene field is not numeric") from exc
        if not math.isfinite(current) or current != expected_current:
            raise HTTPException(status_code=409, detail="Scene field changed since the proposal was created")
        start, end = spans[token_index]
        lines[line_index] = line[:start] + format(suggested, ".15g") + line[end:]
        return "".join(lines)
    raise HTTPException(status_code=404, detail="Entity not found in scene")


def _atomic_write(path: Path, data: bytes, mode: int | None = None):
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(prefix=".aige-scene-repair-", dir=path.parent)
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "wb") as handle:
            handle.write(data)
            handle.flush()
            os.fsync(handle.fileno())
        if mode is not None:
            os.chmod(temporary, mode)
        os.replace(temporary, path)
    finally:
        try:
            temporary.unlink()
        except FileNotFoundError:
            pass


@router.post("/api/projects/{project}/scene-repairs/{proposal_id}/approve")
def approve_scene_repair(project: str, proposal_id: str, request: SceneRepairApprovalRequest):
    """Apply one explicitly approved scalar scene repair after snapshot revalidation."""
    from . import main

    if request.confirm is not True:
        raise HTTPException(status_code=400, detail="Explicit confirmation is required")
    proposal_file = _proposal_path(main, proposal_id)
    if not proposal_file.is_file():
        raise HTTPException(status_code=404, detail="Scene repair proposal not found")
    try:
        record = json.loads(proposal_file.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise HTTPException(status_code=500, detail="Scene repair proposal record is unreadable") from exc
    if not isinstance(record, dict) or record.get("project") != project:
        raise HTTPException(status_code=404, detail="Scene repair proposal not found")
    if record.get("status") != "proposed":
        raise HTTPException(status_code=409, detail="Scene repair proposal is no longer pending")
    allowed = _SCALAR_REPAIR_FIELDS.get(record.get("finding_code"))
    if not allowed or (record.get("component"), record.get("field")) != allowed:
        raise HTTPException(status_code=422, detail="This repair type is not enabled for application")
    suggested = record.get("suggested")
    current = record.get("current")
    if (not isinstance(suggested, (int, float)) or isinstance(suggested, bool)
            or not math.isfinite(suggested)
            or not isinstance(current, (int, float)) or isinstance(current, bool)
            or not math.isfinite(current)):
        raise HTTPException(status_code=422, detail="Repair values must be finite numbers")

    root = main.project_path(project)
    scene_file = _safe_scene_file(root, record.get("scene_path", ""))
    try:
        if scene_file.stat().st_size > main.INSPECT_MAX_FILE_BYTES:
            raise HTTPException(status_code=413, detail="Scene exceeds the safe repair size limit")
        original = scene_file.read_bytes()
    except HTTPException:
        raise
    except OSError as exc:
        raise HTTPException(status_code=422, detail="Scene could not be read") from exc
    snapshot = hashlib.sha256(original).hexdigest()
    if snapshot != record.get("snapshot_sha256"):
        raise HTTPException(status_code=409, detail="Scene changed after proposal; create a new diagnosis")
    try:
        content = original.decode("utf-8")
    except UnicodeError as exc:
        raise HTTPException(status_code=422, detail="Scene must be UTF-8 text") from exc
    summary = main.parse_aige_scene(content)
    if not summary.get("valid") or summary.get("entities_truncated"):
        raise HTTPException(status_code=422, detail="Scene is no longer fully parseable")
    if summary.get("version") != record.get("scene_version"):
        raise HTTPException(status_code=409, detail="Scene format version changed")
    updated_content = _replace_scene_numeric_field(
        content, summary["version"], record["entity_id"], allowed[1], float(current), float(suggested)
    )
    updated_summary = main.parse_aige_scene(updated_content)
    if not updated_summary.get("valid"):
        raise HTTPException(status_code=422, detail="Proposed edit did not produce a valid scene")
    files = [{"path": record["scene_path"], "category": "scene",
              "content": updated_content, "scene_summary": updated_summary}]
    relationships = main.build_project_relationships(files)
    after = main.diagnose_project_structure(files, relationships)
    still_present = any(item.get("code") == record["finding_code"]
                        and item.get("path") == record["scene_path"]
                        and item.get("entity_id") == record["entity_id"]
                        for item in after["findings"])
    if still_present:
        raise HTTPException(status_code=422, detail="Proposed edit did not resolve the selected finding")

    backup_dir = main.TASKS / "scene_repairs" / "backups"
    backup_dir.mkdir(parents=True, exist_ok=True)
    backup_file = backup_dir / f"{proposal_id}.aige"
    try:
        with backup_file.open("xb") as handle:
            handle.write(original)
            handle.flush()
            os.fsync(handle.fileno())
    except FileExistsError as exc:
        raise HTTPException(status_code=409, detail="A backup already exists for this proposal") from exc
    mode = stat.S_IMODE(scene_file.stat().st_mode)
    try:
        if hashlib.sha256(scene_file.read_bytes()).hexdigest() != snapshot:
            raise HTTPException(status_code=409, detail="Scene changed during approval; no edit was applied")
        _atomic_write(scene_file, updated_content.encode("utf-8"), mode)
    except Exception:
        raise

    record.update({
        "status": "applied",
        "applied_at": datetime.now(timezone.utc).isoformat(),
        "applied_sha256": hashlib.sha256(updated_content.encode("utf-8")).hexdigest(),
        "backup_id": proposal_id,
        "automatic_application": False,
        "note": "Applied only after explicit confirmation and exact snapshot revalidation. Original scene backup retained."
    })
    _atomic_write(proposal_file, json.dumps(record, ensure_ascii=False, indent=2).encode("utf-8"))
    main.audit({"event": "scene_repair_applied", "project": project,
                "proposal_id": proposal_id, "scene_path": record["scene_path"],
                "entity_id": record["entity_id"], "finding_code": record["finding_code"],
                "backup_id": proposal_id})
    return record


@router.post("/api/projects/{project}/scene-repairs/{proposal_id}/restore")
def restore_scene_repair(project: str, proposal_id: str, request: SceneRepairApprovalRequest):
    """Restore the exact pre-repair backup after explicit confirmation and snapshot checks."""
    from . import main

    if request.confirm is not True:
        raise HTTPException(status_code=400, detail="Explicit confirmation is required")
    proposal_file = _proposal_path(main, proposal_id)
    if not proposal_file.is_file():
        raise HTTPException(status_code=404, detail="Scene repair proposal not found")
    try:
        record = json.loads(proposal_file.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise HTTPException(status_code=500, detail="Scene repair proposal record is unreadable") from exc
    if not isinstance(record, dict) or record.get("project") != project:
        raise HTTPException(status_code=404, detail="Scene repair proposal not found")
    if record.get("status") != "applied":
        raise HTTPException(status_code=409, detail="Only an applied repair can be restored")

    root = main.project_path(project)
    scene_file = _safe_scene_file(root, record.get("scene_path", ""))
    backup_file = main.TASKS / "scene_repairs" / "backups" / f"{proposal_id}.aige"
    try:
        backup = backup_file.read_bytes()
        current = scene_file.read_bytes()
    except OSError as exc:
        raise HTTPException(status_code=404, detail="Scene or repair backup not found") from exc
    if hashlib.sha256(backup).hexdigest() != record.get("snapshot_sha256"):
        raise HTTPException(status_code=409, detail="Stored backup does not match the original scene snapshot")
    if hashlib.sha256(current).hexdigest() != record.get("applied_sha256"):
        raise HTTPException(status_code=409, detail="Scene changed after repair; refusing to overwrite newer edits")
    try:
        backup_text = backup.decode("utf-8")
    except UnicodeError as exc:
        raise HTTPException(status_code=422, detail="Stored backup is not valid UTF-8") from exc
    restored_summary = main.parse_aige_scene(backup_text)
    if not restored_summary.get("valid"):
        raise HTTPException(status_code=422, detail="Stored backup is not a valid AIGE scene")

    mode = stat.S_IMODE(scene_file.stat().st_mode)
    _atomic_write(scene_file, backup, mode)
    record.update({
        "status": "restored",
        "restored_at": datetime.now(timezone.utc).isoformat(),
        "restored_sha256": hashlib.sha256(backup).hexdigest(),
        "note": "Original scene restored from the verified backup after explicit confirmation."
    })
    _atomic_write(proposal_file, json.dumps(record, ensure_ascii=False, indent=2).encode("utf-8"))
    main.audit({"event": "scene_repair_restored", "project": project,
                "proposal_id": proposal_id, "scene_path": record["scene_path"],
                "entity_id": record["entity_id"], "finding_code": record["finding_code"],
                "backup_id": proposal_id})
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
