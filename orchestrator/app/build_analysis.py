"""Human-invoked, read-only AI analysis of structured build diagnostics."""
from typing import Literal
from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field

from .providers import ProviderError, analyze_build_diagnostics

router = APIRouter()


class BuildDiagnosticsRequest(BaseModel):
    provider: Literal["mock", "openai"] = "mock"
    diagnostics: list[dict] = Field(min_length=1, max_length=50)


@router.post("/api/build-diagnostics/analyze")
def analyze_diagnostics(request: BuildDiagnosticsRequest):
    allowed = {"tool", "severity", "file", "line", "column", "code", "message"}
    safe = []
    for item in request.diagnostics:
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
        safe.append({key: item.get(key) for key in allowed if key in item})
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
