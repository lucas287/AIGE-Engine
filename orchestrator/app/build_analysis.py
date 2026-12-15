"""Human-invoked build diagnosis and review-only source patch proposals."""
import re
from typing import Literal

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field

from . import patches
from .patches import PatchProposalRequest
from .providers import ProviderError, analyze_build_diagnostics, propose_build_patch

router = APIRouter()
MAX_AI_SOURCE_BYTES = 65536
CREDENTIAL_ASSIGNMENT_RE = re.compile(
    r"(?i)(api[_-]?key|access[_-]?token|refresh[_-]?token|client[_-]?secret|"
    r"password|passwd|secret|authorization|private[_-]?key)\\s*[:=]"
)
BEARER_TOKEN_RE = re.compile(r"(?i)Bearer\\s+[A-Za-z0-9._~+/-]{12,}")


class BuildDiagnosticsRequest(BaseModel):
    provider: Literal["mock", "openai"] = "mock"
    diagnostics: list[dict] = Field(min_length=1, max_length=50)


class BuildPatchProposalRequest(BaseModel):
    path: str = Field(min_length=1, max_length=240)
    provider: Literal["mock", "openai"] = "mock"
    diagnostic: dict


def validate_diagnostic(item: dict) -> dict:
    allowed = {"tool", "severity", "file", "line", "column", "code", "message"}
    if not isinstance(item, dict) or set(item) - allowed:
        raise HTTPException(status_code=422, detail="Diagnostic contains unsupported fields")
    if (not isinstance(item.get("tool"), str) or len(item["tool"]) > 20
            or not isinstance(item.get("severity"), str) or len(item["severity"]) > 20
            or not isinstance(item.get("message"), str) or len(item["message"]) > 1000):
        raise HTTPException(status_code=422, detail="Diagnostic fields are invalid")
    for key in ("line", "column"):
        value = item.get(key)
        if value is not None and (not isinstance(value, int) or isinstance(value, bool) or not 1 <= value <= 10000000):
            raise HTTPException(status_code=422, detail=f"{key} must be a positive bounded integer")
    for key, limit in (("file", 500), ("code", 80)):
        value = item.get(key)
        if value is not None and (not isinstance(value, str) or len(value) > limit):
            raise HTTPException(status_code=422, detail=f"{key} is invalid")
    return {key: item.get(key) for key in allowed if key in item}


@router.post("/api/build-diagnostics/analyze")
def analyze_diagnostics(request: BuildDiagnosticsRequest):
    safe = [validate_diagnostic(item) for item in request.diagnostics]
    try:
        analysis = analyze_build_diagnostics(safe, request.provider)
    except ProviderError as exc:
        raise HTTPException(status_code=503, detail=str(exc)) from exc
    return {
        "status": "analyzed",
        "provider": request.provider,
        "diagnostic_count": len(safe),
        "analysis": analysis,
        "changes_proposed": False,
        "approval_required_for_any_future_patch": True,
        "note": "Analysis only. No project files were read or changed, and no commands were executed.",
    }


@router.post("/api/projects/{project}/build-diagnostics/propose-patch", status_code=201)
def propose_diagnostic_patch(project: str, request: BuildPatchProposalRequest):
    """Read one bounded source file and save an AI replacement as a review-only diff."""
    diagnostic = validate_diagnostic(request.diagnostic)
    if diagnostic["severity"].lower() not in {"error", "fatal error"}:
        raise HTTPException(status_code=422, detail="A patch proposal requires an error diagnostic")

    root = patches._project_root(project)
    target = patches._target_file(root, request.path)
    try:
        source_bytes = target.read_bytes()
        if len(source_bytes) > MAX_AI_SOURCE_BYTES:
            raise HTTPException(status_code=413, detail="AI source context is limited to 64 KB")
        source = source_bytes.decode("utf-8")
    except UnicodeError as exc:
        raise HTTPException(status_code=422, detail="Patch target must be UTF-8 text") from exc
    except OSError as exc:
        raise HTTPException(status_code=400, detail="Could not read patch target") from exc

    # Do not send likely credentials to an external model, and never allow
    # redacted placeholders to be written back as if they were real secrets.
    if CREDENTIAL_ASSIGNMENT_RE.search(source) or BEARER_TOKEN_RE.search(source):
        raise HTTPException(
            status_code=422,
            detail="Source appears to contain credential-like data; remove it before requesting AI analysis",
        )

    try:
        proposal = propose_build_patch(diagnostic, source, request.path, request.provider)
    except ProviderError as exc:
        raise HTTPException(status_code=503, detail=str(exc)) from exc

    proposed_content = proposal.get("content") if isinstance(proposal, dict) else None
    summary = proposal.get("summary") if isinstance(proposal, dict) else None
    if not isinstance(proposed_content, str) or not isinstance(summary, str):
        raise HTTPException(status_code=502, detail="AI provider returned an invalid patch proposal")
    if proposed_content == source:
        raise HTTPException(status_code=422, detail="No defensible code change was proposed; source file remains unchanged")

    saved = patches.create_patch_proposal(
        project,
        PatchProposalRequest(path=request.path, content=proposed_content, summary=summary),
    )
    return {
        "status": "proposal_created",
        "provider": request.provider,
        "diagnostic": diagnostic,
        "proposal": saved,
        "file_changed": False,
        "approval_required": True,
        "note": "AI proposal only. Review the diff and explicitly approve it before any file can change.",
    }
