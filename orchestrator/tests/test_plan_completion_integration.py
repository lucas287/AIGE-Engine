from fastapi.testclient import TestClient

from app import main


def test_generate_plan_attempts_each_completion_domain_only_once(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")

    monkeypatch.setattr(
        main,
        "build_task_decomposition_report",
        lambda instruction, files, actions: {
            "status": "review_required",
            "domains": [{
                "domain": "camera",
                "label": "Camera",
                "support": "native",
                "status": "missing",
                "note": "A camera is still missing.",
                "action_types": ["set_camera"],
            }],
        },
    )

    completion_calls = []

    def fake_generate(instruction, context, provider):
        if "AIGE PLAN COMPLETION PASS" not in instruction:
            return [{"type": "create_scene", "name": "Prototype"}]
        completion_calls.append(instruction)
        return [{
            "type": "create_entity",
            "name": f"CompletionMarker_{len(completion_calls)}",
        }]

    monkeypatch.setattr(main, "generate_actions", fake_generate)
    client = TestClient(main.app)
    task_id = client.post("/api/tasks", json={
        "project": "demo",
        "instruction": "Create a prototype with a camera",
    }).json()["task_id"]

    response = client.post(
        f"/api/tasks/{task_id}/generate-plan",
        json={"provider": "mock"},
    )

    assert response.status_code == 200, response.text
    body = response.json()
    assert len(completion_calls) == 1
    assert body["plan_completion_report"]["rounds"] == 1
    assert body["plan_completion_report"]["stop_reason"] == "no_completable_gaps"
    assert body["plan_completion_report"]["attempted_domains"] == ["camera"]
    assert body["plan_completion_report"]["remaining_domains"] == ["camera"]
    assert any(
        action.get("name") == "CompletionMarker_1"
        for action in body["plan"]
    )
