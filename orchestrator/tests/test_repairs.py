import json
from fastapi.testclient import TestClient
from app import main
from app import repairs


client = TestClient(main.app)


def test_repair_proposal_is_not_applied_until_approval(tmp_path, monkeypatch):
    source = tmp_path / "engine"
    source.mkdir()
    target = source / "Physics.cpp"
    target.write_text("float gravity = 9.8f;\n", encoding="utf-8")
    monkeypatch.setattr(repairs, "ENGINE_SOURCE", source)
    monkeypatch.setattr(repairs, "BASE", tmp_path)
    monkeypatch.setattr(repairs, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(repairs, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(repairs, "_generate_edits", lambda *args: {
        "summary": "Correct gravity constant.",
        "edits": [{
            "path": "Physics.cpp", "old_text": "9.8f", "new_text": "9.81f",
            "reason": "Use the expected gravity value."
        }]
    })
    response = client.post("/api/repairs/propose", json={
        "suite": "physics", "exit_code": 8, "stdout": "physics assertion failed"
    })
    assert response.status_code == 200, response.text
    body = response.json()
    assert body["status"] == "proposed"
    assert target.read_text(encoding="utf-8") == "float gravity = 9.8f;\n"

    denied = client.post(f"/api/repairs/{body['repair_id']}/approve", json={"confirm": False})
    assert denied.status_code == 400
    assert target.read_text(encoding="utf-8") == "float gravity = 9.8f;\n"

    approved = client.post(f"/api/repairs/{body['repair_id']}/approve", json={"confirm": True})
    assert approved.status_code == 200, approved.text
    assert approved.json()["status"] == "applied"
    assert target.read_text(encoding="utf-8") == "float gravity = 9.81f;\n"
    backup = tmp_path / "repair_backups" / body["repair_id"] / "Physics.cpp"
    assert backup.read_text(encoding="utf-8") == "float gravity = 9.8f;\n"


def test_repair_rejects_path_traversal_and_non_cpp_files(tmp_path, monkeypatch):
    source = tmp_path / "engine"
    source.mkdir()
    monkeypatch.setattr(repairs, "ENGINE_SOURCE", source)
    with pytest.raises(ValueError):
        repairs._safe_source_file("../outside.cpp")
    with pytest.raises(ValueError):
        repairs._safe_source_file("CMakeLists.txt")


def test_repair_approval_rejects_stale_source(tmp_path, monkeypatch):
    source = tmp_path / "engine"
    source.mkdir()
    target = source / "Physics.cpp"
    target.write_text("before", encoding="utf-8")
    monkeypatch.setattr(repairs, "ENGINE_SOURCE", source)
    monkeypatch.setattr(repairs, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(repairs, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(repairs, "_generate_edits", lambda *args: {
        "summary": "Test stale guard.",
        "edits": [{"path": "Physics.cpp", "old_text": "before", "new_text": "after", "reason": "test"}]
    })
    proposed = client.post("/api/repairs/propose", json={
        "suite": "physics", "exit_code": 1
    }).json()
    target.write_text("changed by another process", encoding="utf-8")
    response = client.post(f"/api/repairs/{proposed['repair_id']}/approve", json={"confirm": True})
    assert response.status_code == 409
    assert target.read_text(encoding="utf-8") == "changed by another process"


import pytest



def test_check_endpoint_runs_tests_and_returns_safe_proposal(tmp_path, monkeypatch):
    source = tmp_path / "engine"
    source.mkdir()
    target = source / "Physics.cpp"
    target.write_text("before", encoding="utf-8")
    monkeypatch.setattr(repairs, "ENGINE_SOURCE", source)
    monkeypatch.setattr(repairs, "BASE", tmp_path)
    monkeypatch.setattr(repairs, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(repairs, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(main, "run_allowlisted_tests", lambda request: {
        "status": "failed", "suite": request.suite, "exit_code": 1,
        "stdout": "test failed", "stderr": ""
    })
    monkeypatch.setattr(repairs, "diagnose_test_result", lambda *args: {
        "summary": "A physics assertion failed.",
        "likely_causes": ["Collision response regression."],
        "next_steps": ["Inspect the collision test and movement resolution."],
        "needs_human_review": True
    })
    monkeypatch.setattr(repairs, "_generate_edits", lambda *args: {
        "summary": "Fix the failing assertion.",
        "edits": [{"path": "Physics.cpp", "old_text": "before", "new_text": "after", "reason": "test fix"}]
    })
    response = client.post("/api/repairs/check", json={"suite": "physics"})
    assert response.status_code == 200, response.text
    body = response.json()
    assert body["test_run"]["status"] == "failed"
    assert body["diagnosis"]["summary"] == "A physics assertion failed."
    assert body["diagnosis"]["needs_human_review"] is True
    assert body["proposal"]["status"] == "proposed"
    assert target.read_text(encoding="utf-8") == "before"


def test_check_endpoint_skips_ai_when_tests_pass(monkeypatch):
    monkeypatch.setattr(main, "run_allowlisted_tests", lambda request: {
        "status": "passed", "suite": request.suite, "exit_code": 0,
        "stdout": "all passed", "stderr": ""
    })
    monkeypatch.setattr(repairs, "_generate_edits", lambda *args: pytest.fail("AI should not be called"))
    response = client.post("/api/repairs/check", json={"suite": "all"})
    assert response.status_code == 200, response.text
    assert response.json()["test_run"]["status"] == "passed"
    assert response.json()["diagnosis"] is None
    assert response.json()["proposal"] is None



def test_repair_history_is_bounded_and_does_not_expose_patch_contents(tmp_path, monkeypatch):
    tasks = tmp_path / "tasks"
    tasks.mkdir()
    monkeypatch.setattr(repairs, "TASKS", tasks)
    repair_id = "repair-" + "a" * 32
    (tasks / f"{repair_id}.json").write_text(json.dumps({
        "repair_id": repair_id,
        "status": "validated",
        "suite": "physics",
        "summary": "Fixed collision response.",
        "created_at": "2026-12-16T10:00:00+00:00",
        "approved_at": "2026-12-16T10:01:00+00:00",
        "retested_at": "2026-12-16T10:02:00+00:00",
        "edits": [{"path": "Physics.cpp", "old_text": "SECRET_OLD", "new_text": "SECRET_NEW"}],
        "last_test_result": {"status": "passed", "exit_code": 0, "stdout": "private log"}
    }), encoding="utf-8")

    response = client.get("/api/repairs/history")
    assert response.status_code == 200, response.text
    body = response.json()
    assert body["count"] == 1
    item = body["items"][0]
    assert item["repair_id"] == repair_id
    assert item["status"] == "validated"
    assert item["last_test_status"] == "passed"
    assert item["last_test_exit_code"] == 0
    assert item["edit_count"] == 1
    assert "edits" not in item
    assert "SECRET_OLD" not in response.text
    assert "private log" not in response.text

    invalid = client.get("/api/repairs/history?limit=101")
    assert invalid.status_code == 422



def test_repair_history_skips_corrupt_and_non_object_records(tmp_path, monkeypatch):
    tasks = tmp_path / "tasks"
    tasks.mkdir()
    monkeypatch.setattr(repairs, "TASKS", tasks)

    valid_id = "repair-" + "b" * 32
    (tasks / f"{valid_id}.json").write_text(json.dumps({
        "repair_id": valid_id,
        "status": "proposed",
        "suite": "all",
        "summary": "Valid record",
        "edits": []
    }), encoding="utf-8")
    (tasks / "repair-corrupt.json").write_text("{not-json", encoding="utf-8")
    (tasks / "repair-array.json").write_text("[]", encoding="utf-8")
    (tasks / "repair-null.json").write_text("null", encoding="utf-8")

    response = client.get("/api/repairs/history")

    assert response.status_code == 200, response.text
    body = response.json()
    assert body["count"] == 1
    assert body["items"][0]["repair_id"] == valid_id


def test_build_check_endpoint_builds_then_prepares_safe_repair(tmp_path, monkeypatch):
    source = tmp_path / "engine"
    source.mkdir()
    target = source / "Physics.cpp"
    target.write_text("before", encoding="utf-8")
    monkeypatch.setattr(repairs, "ENGINE_SOURCE", source)
    monkeypatch.setattr(repairs, "BASE", tmp_path)
    monkeypatch.setattr(repairs, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(repairs, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(main, "run_engine_build_and_tests", lambda request: {
        "status": "failed", "suite": request.suite, "exit_code": 2,
        "stdout": "[build]\nC++ compilation failed", "stderr": "compiler error",
        "build": {"status": "failed", "phase": "build"},
    })
    monkeypatch.setattr(repairs, "diagnose_test_result", lambda *args: {
        "summary": "The C++ build failed.",
        "likely_causes": ["A source compilation error."],
        "next_steps": ["Inspect the compiler diagnostic."],
        "needs_human_review": True,
    })
    monkeypatch.setattr(repairs, "_generate_edits", lambda *args: {
        "summary": "Correct the compile error.",
        "edits": [{"path": "Physics.cpp", "old_text": "before", "new_text": "after", "reason": "Fix the reported source issue."}],
    })
    response = client.post("/api/repairs/build-check", json={"suite": "all"})
    assert response.status_code == 200, response.text
    body = response.json()
    assert body["test_run"]["build"]["phase"] == "build"
    assert body["diagnosis"]["summary"] == "The C++ build failed."
    assert body["proposal"]["status"] == "proposed"
    assert target.read_text(encoding="utf-8") == "before"


def test_retest_failure_prepares_next_approved_only_iteration(tmp_path, monkeypatch):
    source = tmp_path / "engine"
    source.mkdir()
    target = source / "Physics.cpp"
    target.write_text("before", encoding="utf-8")
    tasks = tmp_path / "tasks"
    monkeypatch.setattr(repairs, "ENGINE_SOURCE", source)
    monkeypatch.setattr(repairs, "BASE", tmp_path)
    monkeypatch.setattr(repairs, "TASKS", tasks)
    monkeypatch.setattr(repairs, "AUDIT", tmp_path / "audit.jsonl")
    generated = {"count": 0}

    def fake_generate_edits(*args):
        generated["count"] += 1
        if generated["count"] == 1:
            return {
                "summary": "Initial safe repair.",
                "edits": [{"path": "Physics.cpp", "old_text": "before", "new_text": "after", "reason": "Apply first fix."}],
            }
        return {
            "summary": "Complete the collision fix.",
            "edits": [{"path": "Physics.cpp", "old_text": "after", "new_text": "fixed", "reason": "Address the remaining failing assertion."}],
        }

    monkeypatch.setattr(repairs, "_generate_edits", fake_generate_edits)

    first = client.post("/api/repairs/propose", json={
        "suite": "physics", "exit_code": 1, "stdout": "initial failure"
    })
    assert first.status_code == 200, first.text
    first_id = first.json()["repair_id"]
    approved = client.post(f"/api/repairs/{first_id}/approve", json={"confirm": True})
    assert approved.status_code == 200
    assert target.read_text(encoding="utf-8") == "after"
    project_root = tmp_path / "project"
    project_root.mkdir()
    record_path = tasks / f"{first_id}.json"
    record = json.loads(record_path.read_text(encoding="utf-8"))
    record["project_root"] = str(project_root)
    record_path.write_text(json.dumps(record), encoding="utf-8")
    captured = {}

    def fake_build_and_test(request):
        captured["project_root"] = request.project_root
        return {
        "status": "failed", "suite": request.suite, "exit_code": 8,
        "stdout": "1/1 Test #1: aige_physics_tests ....***Failed 0.1 sec",
        "stderr": "", "test_summary": {"test_count": 1, "counts": {"passed": 0, "failed": 1},
        "test_cases": [{"name": "aige_physics_tests", "status": "failed"}], "complete": True},
        }

    monkeypatch.setattr(main, "run_engine_build_and_tests", fake_build_and_test)
    monkeypatch.setattr(repairs, "diagnose_test_result", lambda *args: {
        "summary": "The same physics test still fails.",
        "likely_causes": ["The previous change was incomplete."],
        "next_steps": ["Inspect the remaining collision response."],
        "needs_human_review": True,
    })
    retested = client.post(f"/api/repairs/{first_id}/retest")
    assert retested.status_code == 200, retested.text
    body = retested.json()
    assert body["status"] == "tests_failed"
    assert body["diagnosis"]["summary"] == "The same physics test still fails."
    assert body["next_proposal"]["status"] == "proposed"
    assert body["next_proposal"]["iteration"] == 2
    assert captured["project_root"] == str(project_root)
    next_id = body["next_proposal"]["repair_id"]
    assert target.read_text(encoding="utf-8") == "after"

    second = client.get(f"/api/repairs/{next_id}")
    assert second.status_code == 200
    assert second.json()["status"] == "proposed"
    assert second.json()["iteration"] == 2
    assert second.json()["parent_repair_id"] == first_id
    assert second.json()["project_root"] == str(project_root)


def test_retest_stops_proposing_after_iteration_limit(tmp_path, monkeypatch):
    source = tmp_path / "engine"
    source.mkdir()
    target = source / "Physics.cpp"
    target.write_text("fixed", encoding="utf-8")
    tasks = tmp_path / "tasks"
    tasks.mkdir()
    monkeypatch.setattr(repairs, "ENGINE_SOURCE", source)
    monkeypatch.setattr(repairs, "TASKS", tasks)
    monkeypatch.setattr(repairs, "AUDIT", tmp_path / "audit.jsonl")
    repair_id = "repair-" + "c" * 32
    (tasks / f"{repair_id}.json").write_text(json.dumps({
        "repair_id": repair_id, "status": "applied", "suite": "physics",
        "iteration": repairs.MAX_REPAIR_ITERATIONS, "edits": [],
    }), encoding="utf-8")
    monkeypatch.setattr(main, "run_engine_build_and_tests", lambda request: {
        "status": "failed", "suite": request.suite, "exit_code": 1,
        "stdout": "failed", "stderr": "",
    })
    monkeypatch.setattr(repairs, "_generate_edits", lambda *args: pytest.fail("retry limit must prevent another proposal"))
    response = client.post(f"/api/repairs/{repair_id}/retest")
    assert response.status_code == 200
    assert response.json()["next_proposal"] is None
    assert response.json()["iteration"] == repairs.MAX_REPAIR_ITERATIONS

