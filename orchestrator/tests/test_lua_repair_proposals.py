import json

from fastapi.testclient import TestClient

from app import main


client = TestClient(main.app)


def _applied_failed_task(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    scripts = project / "Assets" / "Scripts"
    scripts.mkdir(parents=True)
    (scripts / "player.lua").write_text(
        "function OnUpdate(dt)\\n  broken_call()\\nend\\n",
        encoding="utf-8",
    )
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Create a playable survival prototype",
    }).json()["task_id"]
    task = main.read_task(task_id)
    task["status"] = "applied"
    task["plan"] = [{"type": "create_entity", "name": "Player"}]
    task["validation"] = {
        "status": "failed",
        "suite": "gameplay",
        "validated_at": "2026-12-21T12:00:00+00:00",
        "test_run": {"status": "failed", "exit_code": 8, "stderr": "Lua runtime failure"},
        "diagnosis": {
            "summary": "Player script calls an unknown function.",
            "likely_causes": ["Unsupported Lua API"],
            "next_steps": ["Replace the unsupported call with a documented API."],
            "needs_human_review": True,
        },
    }
    main.task_path(task_id).write_text(json.dumps(task), encoding="utf-8")
    return task_id, project


def test_failed_gameplay_validation_generates_reviewable_existing_lua_update(tmp_path, monkeypatch):
    task_id, project = _applied_failed_task(tmp_path, monkeypatch)
    captured = {}

    def fake_generate(instruction, context, provider):
        captured["provider"] = provider
        captured["instruction"] = instruction
        captured["context_paths"] = [item["path"] for item in context]
        return [{
            "type": "update_lua_script",
            "entity_id": "Player",
            "script_path": "Scripts/player.lua",
            "script_content": "function OnUpdate(dt)\\n  print('safe')\\nend\\n",
        }]

    monkeypatch.setattr(main, "generate_actions", fake_generate)
    response = client.post(f"/api/tasks/{task_id}/propose-lua-repair")
    assert response.status_code == 200, response.text
    body = response.json()
    assert body["task"]["status"] == "planned"
    assert body["task"]["repair_proposal_status"] == "proposed"
    assert body["proposal"][0]["type"] == "update_lua_script"
    assert "Unsupported Lua API" in captured["instruction"]
    assert captured["provider"] == "openai"
    assert captured["context_paths"] == ["Assets/Scripts/player.lua"]
    assert "broken_call" in body["proposal"][0]["script_diff"]
    assert "safe" in body["proposal"][0]["script_diff"]
    assert (project / "Assets" / "Scripts" / "player.lua").read_text(encoding="utf-8").find("broken_call") >= 0
    assert not (project / ".aige" / "ai" / "approved.plan").exists()


def test_lua_repair_rejects_non_lua_actions_from_provider(tmp_path, monkeypatch):
    task_id, project = _applied_failed_task(tmp_path, monkeypatch)
    monkeypatch.setattr(main, "generate_actions", lambda instruction, context, provider: [
        {"type": "create_entity", "name": "Unexpected"}
    ])
    response = client.post(f"/api/tasks/{task_id}/propose-lua-repair")
    assert response.status_code == 422
    assert not (project / ".aige" / "ai" / "approved.plan").exists()


def test_lua_repair_rejects_tasks_without_failed_validation(tmp_path, monkeypatch):
    task_id, _ = _applied_failed_task(tmp_path, monkeypatch)
    task = main.read_task(task_id)
    task["validation"]["status"] = "passed"
    main.task_path(task_id).write_text(json.dumps(task), encoding="utf-8")
    response = client.post(f"/api/tasks/{task_id}/propose-lua-repair")
    assert response.status_code == 409
