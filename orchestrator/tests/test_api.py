import json
from fastapi.testclient import TestClient
from app import main

client = TestClient(main.app)

def test_health_and_policy():
    assert client.get("/health").json()["status"] == "ok"
    policy = client.get("/api/policy").json()
    assert policy["autonomy"] == "bounded"
    assert policy["shell_access"] == "disabled_by_default"

def test_task_requires_existing_project(tmp_path, monkeypatch):
    monkeypatch.setattr(main, "WORKSPACE", tmp_path)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    response = client.post("/api/tasks", json={"project": "missing", "instruction": "Crie um jogo"})
    assert response.status_code == 404

def test_task_is_persisted_and_retrievable(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    response = client.post("/api/tasks", json={"project": "demo", "instruction": "Crie um prototipo"})
    assert response.status_code == 202
    task = response.json()
    assert task["status"] == "queued"
    assert client.get(f"/api/tasks/{task['task_id']}").json()["instruction"] == "Crie um prototipo"

def test_context_lists_only_supported_files(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    project.mkdir(parents=True)
    (project / "scene.scene").write_text("scene")
    (project / "secret.key").write_text("do not index")
    (project / "build").mkdir()
    (project / "build" / "generated.cpp").write_text("ignore")
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    response = client.get("/api/projects/demo/context")
    assert response.status_code == 200
    paths = [item["path"] for item in response.json()["files"]]
    assert paths == ["scene.scene"]
