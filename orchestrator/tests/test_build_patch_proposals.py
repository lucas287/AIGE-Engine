from fastapi.testclient import TestClient

from app import main
from app import build_analysis
from app import patches

client = TestClient(main.app)


def _diagnostic():
    return {
        "tool": "msvc", "severity": "error", "file": "src/Player.cpp",
        "line": 42, "column": 7, "code": "C2065",
        "message": "undeclared identifier 'speed'",
    }


def _workspace(monkeypatch, tmp_path):
    workspace = tmp_path / "projects"
    project = workspace / "demo"
    project.mkdir(parents=True)
    monkeypatch.setattr(patches, "WORKSPACE", workspace)
    monkeypatch.setattr(patches, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(patches, "AUDIT", tmp_path / "audit.jsonl")
    source = project / "src" / "Player.cpp"
    source.parent.mkdir()
    source.write_text("int main() { return speed; }\n", encoding="utf-8")
    return project, source


def test_ai_patch_proposal_creates_review_diff_without_changing_file(monkeypatch, tmp_path):
    project, source = _workspace(monkeypatch, tmp_path)
    original = source.read_text(encoding="utf-8")

    monkeypatch.setattr(
        build_analysis,
        "propose_build_patch",
        lambda diagnostic, content, path, provider: {
            "content": "int main() { return 0; }\n",
            "summary": "Replace the undeclared identifier with a defined value.",
        },
    )
    response = client.post(
        "/api/projects/demo/build-diagnostics/propose-patch",
        json={"path": "src/Player.cpp", "provider": "mock", "diagnostic": _diagnostic()},
    )

    assert response.status_code == 201
    body = response.json()
    assert body["status"] == "proposal_created"
    assert body["file_changed"] is False
    assert body["approval_required"] is True
    assert "int main() { return 0; }" in body["proposal"]["diff"]
    assert source.read_text(encoding="utf-8") == original


def test_mock_provider_does_not_fabricate_a_fix(monkeypatch, tmp_path):
    project, source = _workspace(monkeypatch, tmp_path)
    original = source.read_text(encoding="utf-8")

    response = client.post(
        "/api/projects/demo/build-diagnostics/propose-patch",
        json={"path": "src/Player.cpp", "provider": "mock", "diagnostic": _diagnostic()},
    )

    assert response.status_code == 422
    assert source.read_text(encoding="utf-8") == original


def test_patch_proposal_rejects_credential_like_source(monkeypatch, tmp_path):
    project, source = _workspace(monkeypatch, tmp_path)
    source.write_text('const char* api_key = "do-not-send";\n', encoding="utf-8")

    response = client.post(
        "/api/projects/demo/build-diagnostics/propose-patch",
        json={"path": "src/Player.cpp", "provider": "mock", "diagnostic": _diagnostic()},
    )

    assert response.status_code == 422
    assert "credential-like" in response.json()["detail"]


def test_patch_proposal_rejects_non_error_diagnostic(monkeypatch, tmp_path):
    _workspace(monkeypatch, tmp_path)
    diagnostic = _diagnostic()
    diagnostic["severity"] = "warning"

    response = client.post(
        "/api/projects/demo/build-diagnostics/propose-patch",
        json={"path": "src/Player.cpp", "provider": "mock", "diagnostic": diagnostic},
    )

    assert response.status_code == 422


def test_patch_proposal_rejects_path_traversal(monkeypatch, tmp_path):
    _workspace(monkeypatch, tmp_path)

    response = client.post(
        "/api/projects/demo/build-diagnostics/propose-patch",
        json={"path": "../outside.cpp", "provider": "mock", "diagnostic": _diagnostic()},
    )

    assert response.status_code == 422



def _create_applied_patch(project, source):
    proposed = "int main() { return 0; }\n"
    created = client.post(
        "/api/projects/demo/patch-proposals",
        json={"path": "src/Player.cpp", "content": proposed, "summary": "Test patch"},
    )
    assert created.status_code == 201
    proposal_id = created.json()["proposal_id"]
    approved = client.post(
        f"/api/patch-proposals/{proposal_id}/approve",
        json={"confirm": True},
    )
    assert approved.status_code == 200
    assert source.read_text(encoding="utf-8") == proposed
    return proposal_id


def test_approved_patch_can_be_rolled_back_from_integrity_checked_backup(monkeypatch, tmp_path):
    project, source = _workspace(monkeypatch, tmp_path)
    original = source.read_text(encoding="utf-8")
    proposal_id = _create_applied_patch(project, source)

    response = client.post(
        f"/api/patch-proposals/{proposal_id}/rollback",
        json={"confirm": True},
    )

    assert response.status_code == 200
    assert response.json()["status"] == "rolled_back"
    assert source.read_text(encoding="utf-8") == original
    assert (project / ".aige" / "ai" / "backups" / f"{proposal_id}-Player.cpp.bak").is_file()


def test_rollback_requires_explicit_confirmation(monkeypatch, tmp_path):
    project, source = _workspace(monkeypatch, tmp_path)
    proposal_id = _create_applied_patch(project, source)
    patched = source.read_text(encoding="utf-8")

    response = client.post(
        f"/api/patch-proposals/{proposal_id}/rollback",
        json={"confirm": False},
    )

    assert response.status_code == 400
    assert source.read_text(encoding="utf-8") == patched


def test_rollback_refuses_to_overwrite_changes_made_after_patch(monkeypatch, tmp_path):
    project, source = _workspace(monkeypatch, tmp_path)
    proposal_id = _create_applied_patch(project, source)
    source.write_text("// newer user work\n", encoding="utf-8")

    response = client.post(
        f"/api/patch-proposals/{proposal_id}/rollback",
        json={"confirm": True},
    )

    assert response.status_code == 409
    assert source.read_text(encoding="utf-8") == "// newer user work\n"


def test_rollback_rejects_modified_backup(monkeypatch, tmp_path):
    project, source = _workspace(monkeypatch, tmp_path)
    proposal_id = _create_applied_patch(project, source)
    backup = project / ".aige" / "ai" / "backups" / f"{proposal_id}-Player.cpp.bak"
    backup.write_text("// tampered backup\n", encoding="utf-8")

    response = client.post(
        f"/api/patch-proposals/{proposal_id}/rollback",
        json={"confirm": True},
    )

    assert response.status_code == 409
    assert source.read_text(encoding="utf-8") == "int main() { return 0; }\n"
