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
        "function OnUpdate(dt)\n  broken_call()\nend\n",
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
            "script_content": "function OnUpdate(dt)\n  print('safe')\nend\n",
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


def test_lua_repair_requires_editor_receipt_and_validation_before_retry(tmp_path, monkeypatch):
    task_id, project = _applied_failed_task(tmp_path, monkeypatch)
    generated = {"count": 0}

    def fake_generate(instruction, context, provider):
        generated["count"] += 1
        content = (
            "function OnUpdate(dt)\n  first_fix()\nend\n"
            if generated["count"] == 1
            else "function OnUpdate(dt)\n  second_fix()\nend\n"
        )
        return [{
            "type": "update_lua_script",
            "entity_id": "Player",
            "script_path": "Scripts/player.lua",
            "script_content": content,
        }]

    monkeypatch.setattr(main, "generate_actions", fake_generate)
    first = client.post(f"/api/tasks/{task_id}/propose-lua-repair")
    assert first.status_code == 200, first.text
    assert first.json()["task"]["repair_iteration"] == 1
    assert first.json()["task"]["repair_history"][-1]["status"] == "proposed"

    # A second proposal cannot bypass explicit approval.
    pending = client.post(f"/api/tasks/{task_id}/propose-lua-repair")
    assert pending.status_code == 409

    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200, approved.text
    assert approved.json()["repair_proposal_status"] == "approved"
    assert approved.json()["repair_history"][-1]["status"] == "approved"

    # The orchestrator must wait for the native editor's matching receipt.
    waiting = client.post(f"/api/tasks/{task_id}/propose-lua-repair")
    assert waiting.status_code == 409

    ai_dir = project / ".aige" / "ai"
    staged = ai_dir / "staged" / task_id / "Scripts" / "player.lua"
    assert staged.is_file()
    (project / "Assets" / "Scripts" / "player.lua").write_text(
        staged.read_text(encoding="utf-8"), encoding="utf-8"
    )
    published = approved.json()["published_batch"]
    (ai_dir / "approved.plan").unlink()
    (ai_dir / "batch.journal").write_text(
        "\\n".join([
            "AIGE_BATCH_JOURNAL_V1", "completed", task_id, published["batch_id"],
            "1", "1", str(approved.json()["editor_action_count"]),
            published["content_sha256"], "",
        ]),
        encoding="utf-8",
    )
    (ai_dir / "last_result.txt").write_text(
        "\\n".join([
            "AIGE_RESULT_V2", task_id, "applied",
            str(approved.json()["editor_action_count"]),
            published["content_sha256"], "",
        ]),
        encoding="utf-8",
    )
    applied = client.get(f"/api/tasks/{task_id}")
    assert applied.status_code == 200
    assert applied.json()["status"] == "applied"
    assert applied.json()["repair_proposal_status"] == "applied"
    assert applied.json()["repair_history"][-1]["status"] == "applied"

    monkeypatch.setattr(main, "run_engine_build_and_tests", lambda request: {
        "status": "failed", "suite": request.suite, "exit_code": 8,
        "stdout": "Lua gameplay assertion failed", "stderr": "",
    })
    monkeypatch.setattr(main, "diagnose_test_result", lambda *args: {
        "summary": "The first Lua repair did not resolve gameplay validation.",
        "likely_causes": ["A remaining script behavior issue."],
        "next_steps": ["Review the updated script."],
        "needs_human_review": True,
    })
    validated = client.post(f"/api/tasks/{task_id}/validate")
    assert validated.status_code == 200, validated.text
    assert validated.json()["validation"]["status"] == "failed"
    assert validated.json()["task"]["repair_proposal_status"] == "validated"
    assert validated.json()["task"]["repair_history"][-1]["validation_status"] == "failed"

    # Only after a failed re-validation may a second bounded proposal be created.
    second = client.post(f"/api/tasks/{task_id}/propose-lua-repair")
    assert second.status_code == 200, second.text
    assert second.json()["task"]["repair_iteration"] == 2
    assert second.json()["task"]["repair_history"][-1]["status"] == "proposed"
    assert generated["count"] == 2
