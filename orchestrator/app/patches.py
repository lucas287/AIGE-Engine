"""Human-approved, bounded file patch proposals for the AIGE Orchestrator.

This module never edits a project file when a proposal is created. Applying a
proposal requires a separate explicit confirmation and a fresh source-hash check.
"""
from datetime import datetime, timezone
from difflib import unified_diff
from hashlib import sha256
from pathlib import Path
import json
import os
import re
from uuid import uuid4

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field

router = APIRouter()
BASE = Path(__file__).resolve().parents[2]
WORKSPACE = Path(os.getenv("AIGE_WORKSPACE", str(BASE / "projects"))).resolve()
TASKS = BASE / "tasks"
AUDIT = BASE / "audit.jsonl"

ALLOWED_SUFFIXES = {".cpp", ".hpp", ".h", ".lua", ".json", ".md", ".txt", ".scene", ".aige", ".mtl", ".obj"}
IGNORED_PARTS = {".git", "build", "node_modules", ".venv", "__pycache__", ".aige"}
MAX_SOURCE_BYTES = 262144
MAX_PATCH_BYTES = 262144


class PatchProposalRequest(BaseModel):
    path: str = Field(min_length=1, max_length=240)
    content: str = Field(max_length=262144)
    summary: str = Field(default="AI-proposed file update", max_length=240)


class PatchApprovalRequest(BaseModel):
    confirm: bool = False


def _audit(event: dict) -> None:
    AUDIT.parent.mkdir(parents=True, exist_ok=True)
    record = {"time": datetime.now(timezone.utc).isoformat(), **event}
    with AUDIT.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record, ensure_ascii=False) + "\n")


def _project_root(project: str) -> Path:
    if not re.fullmatch(r"[a-zA-Z0-9_-]{1,64}", project):
        raise HTTPException(status_code=400, detail="Invalid project name")
    root = (WORKSPACE / project).resolve()
    if root == WORKSPACE or WORKSPACE not in root.parents or not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    return root


def _target_file(root: Path, relative: str) -> Path:
    rel = Path(relative)
    if (rel.is_absolute() or "\\" in relative or ":" in relative or
            any(part in {"", ".", ".."} for part in rel.parts) or
            any(part.lower() in IGNORED_PARTS for part in rel.parts) or
            rel.suffix.lower() not in ALLOWED_SUFFIXES):
        raise HTTPException(status_code=422, detail="Target must be an allowed project-relative text file")
    target = root.joinpath(*rel.parts)
    # Reject symlinks in every existing path component, not only the final file.
    current = root
    for part in rel.parts:
        current = current / part
        if current.is_symlink():
            raise HTTPException(status_code=422, detail="Symbolic links are not valid patch targets")
    resolved = target.resolve()
    if root not in resolved.parents:
        raise HTTPException(status_code=422, detail="Target escapes the project directory")
    if not resolved.exists() or not resolved.is_file():
        raise HTTPException(status_code=404, detail="Patch target must already exist")
    if resolved.stat().st_size > MAX_SOURCE_BYTES:
        raise HTTPException(status_code=413, detail="Source file exceeds the 256 KB patch limit")
    return resolved


def _proposal_path(proposal_id: str) -> Path:
    if not re.fullmatch(r"patch-[a-f0-9]{32}", proposal_id):
        raise HTTPException(status_code=400, detail="Invalid patch proposal id")
    return TASKS / "patches" / f"{proposal_id}.json"


def _read_proposal(proposal_id: str) -> dict:
    path = _proposal_path(proposal_id)
    if not path.is_file():
        raise HTTPException(status_code=404, detail="Patch proposal not found")
    return json.loads(path.read_text(encoding="utf-8"))


@router.post("/api/projects/{project}/patch-proposals", status_code=201)
def create_patch_proposal(project: str, request: PatchProposalRequest):
    root = _project_root(project)
    target = _target_file(root, request.path)
    try:
        original = target.read_text(encoding="utf-8")
    except UnicodeError as exc:
        raise HTTPException(status_code=422, detail="Patch target must be UTF-8 text") from exc
    proposed_bytes = request.content.encode("utf-8")
    if len(proposed_bytes) > MAX_PATCH_BYTES or "\x00" in request.content:
        raise HTTPException(status_code=413, detail="Proposed content exceeds the 256 KB text limit")
    if original == request.content:
        raise HTTPException(status_code=422, detail="Proposed content is identical to the current file")
    proposal_id = f"patch-{uuid4().hex}"
    diff = "".join(unified_diff(
        original.splitlines(keepends=True),
        request.content.splitlines(keepends=True),
        fromfile=f"a/{request.path}",
        tofile=f"b/{request.path}",
    ))
    proposal = {
        "proposal_id": proposal_id,
        "project": project,
        "path": request.path,
        "summary": request.summary,
        "status": "pending_approval",
        "created_at": datetime.now(timezone.utc).isoformat(),
        "original_sha256": sha256(original.encode("utf-8")).hexdigest(),
        "proposed_sha256": sha256(proposed_bytes).hexdigest(),
        "diff": diff,
        "proposed_content": request.content,
        "note": "Proposal only. The project file has not been changed.",
    }
    store = _proposal_path(proposal_id)
    store.parent.mkdir(parents=True, exist_ok=True)
    store.write_text(json.dumps(proposal, ensure_ascii=False, indent=2), encoding="utf-8")
    _audit({"event": "file_patch_proposed", "proposal_id": proposal_id, "project": project, "path": request.path})
    # Do not return the full source twice; the unified diff is the review surface.
    return {key: value for key, value in proposal.items() if key != "proposed_content"}


@router.get("/api/patch-proposals/{proposal_id}")
def get_patch_proposal(proposal_id: str):
    proposal = _read_proposal(proposal_id)
    return {key: value for key, value in proposal.items() if key != "proposed_content"}


@router.post("/api/patch-proposals/{proposal_id}/approve")
def approve_patch_proposal(proposal_id: str, request: PatchApprovalRequest):
    if request.confirm is not True:
        raise HTTPException(status_code=400, detail="Explicit confirmation is required")
    proposal = _read_proposal(proposal_id)
    if proposal.get("status") != "pending_approval":
        raise HTTPException(status_code=409, detail="Only pending patch proposals can be approved")
    root = _project_root(proposal["project"])
    target = _target_file(root, proposal["path"])
    try:
        current = target.read_text(encoding="utf-8")
    except UnicodeError as exc:
        raise HTTPException(status_code=422, detail="Patch target is no longer UTF-8 text") from exc
    current_hash = sha256(current.encode("utf-8")).hexdigest()
    if current_hash != proposal["original_sha256"]:
        raise HTTPException(status_code=409, detail="Source file changed after proposal; generate a new diff")
    content = proposal.get("proposed_content")
    if not isinstance(content, str) or sha256(content.encode("utf-8")).hexdigest() != proposal["proposed_sha256"]:
        raise HTTPException(status_code=409, detail="Stored proposal integrity check failed")

    # Build the backup directory one component at a time. Never follow a
    # pre-existing symlink in the project's hidden metadata path.
    backup_dir = root
    for part in (".aige", "ai", "backups"):
        backup_dir = backup_dir / part
        if backup_dir.is_symlink():
            raise HTTPException(status_code=422, detail="Backup path must not contain symbolic links")
        try:
            backup_dir.mkdir(exist_ok=True)
        except FileExistsError:
            pass
        if backup_dir.is_symlink() or not backup_dir.is_dir():
            raise HTTPException(status_code=422, detail="Backup path is not a safe directory")
        resolved_dir = backup_dir.resolve()
        if root not in resolved_dir.parents:
            raise HTTPException(status_code=422, detail="Backup directory escapes project")

    backup = backup_dir / f"{proposal_id}-{target.name}.bak"
    temp = target.with_name(f".{target.name}.{proposal_id}.tmp")
    backup_created = False
    temp_created = False
    try:
        # Exclusive creation prevents overwriting any pre-existing backup/temp.
        with backup.open("x", encoding="utf-8", newline="") as handle:
            backup_created = True
            handle.write(current)
        with temp.open("x", encoding="utf-8", newline="") as handle:
            temp_created = True
            handle.write(content)

        # Recheck immediately before replacement to reduce the stale-write race.
        latest = target.read_text(encoding="utf-8")
        if sha256(latest.encode("utf-8")).hexdigest() != proposal["original_sha256"]:
            raise HTTPException(status_code=409, detail="Source file changed while patch was being applied")
        os.replace(temp, target)
        temp_created = False
    except HTTPException:
        if temp_created:
            temp.unlink(missing_ok=True)
        if backup_created:
            backup.unlink(missing_ok=True)
        raise
    except Exception as exc:
        if temp_created:
            temp.unlink(missing_ok=True)
        if backup_created:
            backup.unlink(missing_ok=True)
        raise HTTPException(status_code=500, detail="Could not safely apply patch; original file was preserved") from exc

    proposal["status"] = "applied"
    proposal["approved_at"] = datetime.now(timezone.utc).isoformat()
    proposal["backup_path"] = backup.relative_to(root).as_posix()
    proposal["note"] = "Approved patch applied atomically. Original file backup retained."
    _proposal_path(proposal_id).write_text(json.dumps(proposal, ensure_ascii=False, indent=2), encoding="utf-8")
    _audit({"event": "file_patch_applied", "proposal_id": proposal_id, "project": proposal["project"],
            "path": proposal["path"], "backup": proposal["backup_path"]})
    return {key: value for key, value in proposal.items() if key != "proposed_content"}



@router.post("/api/patch-proposals/{proposal_id}/rollback")
def rollback_patch_proposal(proposal_id: str, request: PatchApprovalRequest):
    """Restore the exact pre-patch source, but only while the applied patch is untouched."""
    if request.confirm is not True:
        raise HTTPException(status_code=400, detail="Explicit confirmation is required")

    proposal = _read_proposal(proposal_id)
    if proposal.get("status") != "applied":
        raise HTTPException(status_code=409, detail="Only an applied patch can be rolled back")

    root = _project_root(proposal["project"])
    target = _target_file(root, proposal["path"])
    try:
        current = target.read_text(encoding="utf-8")
    except UnicodeError as exc:
        raise HTTPException(status_code=422, detail="Patched file is no longer UTF-8 text") from exc

    if sha256(current.encode("utf-8")).hexdigest() != proposal.get("proposed_sha256"):
        raise HTTPException(
            status_code=409,
            detail="Patched file changed after approval; refusing to overwrite newer work",
        )

    expected_backup_rel = f".aige/ai/backups/{proposal_id}-{target.name}.bak"
    if proposal.get("backup_path") != expected_backup_rel:
        raise HTTPException(status_code=409, detail="Recorded backup path is invalid")

    backup_dir = root / ".aige" / "ai" / "backups"
    current_dir = root
    for part in (".aige", "ai", "backups"):
        current_dir = current_dir / part
        if current_dir.is_symlink() or not current_dir.is_dir():
            raise HTTPException(status_code=422, detail="Backup path is missing or contains a symbolic link")
        if root not in current_dir.resolve().parents:
            raise HTTPException(status_code=422, detail="Backup directory escapes project")

    backup = backup_dir / f"{proposal_id}-{target.name}.bak"
    if backup.is_symlink() or not backup.is_file():
        raise HTTPException(status_code=409, detail="Original backup is missing or unsafe")
    try:
        original = backup.read_text(encoding="utf-8")
    except UnicodeError as exc:
        raise HTTPException(status_code=422, detail="Original backup is not UTF-8 text") from exc

    if sha256(original.encode("utf-8")).hexdigest() != proposal.get("original_sha256"):
        raise HTTPException(status_code=409, detail="Original backup integrity check failed")

    temp = target.with_name(f".{target.name}.{proposal_id}.rollback.tmp")
    temp_created = False
    try:
        with temp.open("x", encoding="utf-8", newline="") as handle:
            temp_created = True
            handle.write(original)
        latest = target.read_text(encoding="utf-8")
        if sha256(latest.encode("utf-8")).hexdigest() != proposal.get("proposed_sha256"):
            raise HTTPException(status_code=409, detail="Patched file changed while rollback was being prepared")
        os.replace(temp, target)
        temp_created = False
    except HTTPException:
        if temp_created:
            temp.unlink(missing_ok=True)
        raise
    except Exception as exc:
        if temp_created:
            temp.unlink(missing_ok=True)
        raise HTTPException(status_code=500, detail="Could not safely restore the original file") from exc

    proposal["status"] = "rolled_back"
    proposal["rolled_back_at"] = datetime.now(timezone.utc).isoformat()
    proposal["note"] = "Original file restored from the integrity-checked backup."
    _proposal_path(proposal_id).write_text(json.dumps(proposal, ensure_ascii=False, indent=2), encoding="utf-8")
    _audit({
        "event": "file_patch_rolled_back",
        "proposal_id": proposal_id,
        "project": proposal["project"],
        "path": proposal["path"],
        "backup": expected_backup_rel,
    })
    return {key: value for key, value in proposal.items() if key != "proposed_content"}
