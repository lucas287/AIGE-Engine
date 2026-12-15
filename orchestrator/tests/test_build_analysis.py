from fastapi.testclient import TestClient

from app import main
from app import build_analysis
from app import providers

client = TestClient(main.app)


def _diagnostic():
    return {
        "tool": "msvc", "severity": "error", "file": "src/Player.cpp",
        "line": 42, "column": 7, "code": "C2065",
        "message": "undeclared identifier 'speed'",
    }


def test_mock_analysis_is_read_only_and_structured():
    response = client.post("/api/build-diagnostics/analyze", json={
        "provider": "mock", "diagnostics": [_diagnostic()]
    })
    assert response.status_code == 200
    body = response.json()
    assert body["status"] == "analyzed"
    assert body["analysis"]["changes_proposed"] is False
    assert body["approval_required_for_any_future_patch"] is True
    assert body["diagnostic_count"] == 1


def test_analysis_rejects_unknown_fields():
    item = _diagnostic()
    item["shell_command"] = "dangerous"
    response = client.post("/api/build-diagnostics/analyze", json={
        "provider": "mock", "diagnostics": [item]
    })
    assert response.status_code == 422


def test_analysis_rejects_invalid_line_numbers():
    item = _diagnostic()
    item["line"] = -1
    response = client.post("/api/build-diagnostics/analyze", json={
        "provider": "mock", "diagnostics": [item]
    })
    assert response.status_code == 422


def test_openai_analysis_requires_key(monkeypatch):
    monkeypatch.delenv("OPENAI_API_KEY", raising=False)
    response = client.post("/api/build-diagnostics/analyze", json={
        "provider": "openai", "diagnostics": [_diagnostic()]
    })
    assert response.status_code == 503
    assert "OPENAI_API_KEY" in response.json()["detail"]


def test_openai_analysis_response_is_sanitized(monkeypatch):
    monkeypatch.setenv("OPENAI_API_KEY", "test-key")
    class FakeResponse:
        def raise_for_status(self):
            return None
        def json(self):
            return {"choices": [{"message": {"content":
                '{"summary":"Likely missing variable","likely_causes":["Declaration missing"],'
                '"recommended_checks":["Inspect scope"],"confidence":"medium",'
                '"changes_proposed":true,"extra":"ignored"}'
            }}]}
    monkeypatch.setattr(providers.httpx, "post", lambda *args, **kwargs: FakeResponse())
    result = providers.analyze_build_diagnostics([_diagnostic()], "openai")
    assert result["summary"] == "Likely missing variable"
    assert result["changes_proposed"] is False
    assert "extra" not in result
