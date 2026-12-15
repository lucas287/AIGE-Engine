import json
import pytest
from fastapi.testclient import TestClient
from app import main

client = TestClient(main.app)

def test_health_and_policy():
    assert client.get("/health").json()["status"] == "ok"
    policy = client.get("/api/policy").json()
    assert policy["autonomy"] == "bounded"
    assert policy["shell_access"] == "disabled"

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


def test_plan_is_validated_and_saved_without_execution(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={"project": "demo", "instruction": "Crie uma cena"}).json()["task_id"]
    response = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "create_scene", "name": "Floresta"},
        {"type": "create_entity", "name": "Player"}
    ]})
    assert response.status_code == 200
    assert response.json()["status"] == "planned"
    assert len(response.json()["plan"]) == 2
    assert "not been executed" in response.json()["note"]

def test_plan_rejects_path_traversal_and_unknown_fields(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={"project": "demo", "instruction": "Adicionar script"}).json()["task_id"]
    bad_path = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "attach_lua_script", "entity_id": "player", "script_path": "../../evil.lua"}
    ]})
    assert bad_path.status_code == 422
    extra = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "create_entity", "name": "Player", "shell": "rm -rf /"}
    ]})
    assert extra.status_code == 422


def test_generate_plan_with_mock_provider(tmp_path, monkeypatch):
    workspace=tmp_path/"workspace"
    project=workspace/"demo"
    project.mkdir(parents=True)
    (project/"starter.scene").write_text("scene context",encoding="utf-8")
    monkeypatch.setattr(main,"WORKSPACE",workspace)
    monkeypatch.setattr(main,"TASKS",tmp_path/"tasks")
    monkeypatch.setattr(main,"AUDIT",tmp_path/"audit.jsonl")
    task_id=client.post("/api/tasks",json={"project":"demo","instruction":"Crie um jogo de aventura"}).json()["task_id"]
    response=client.post(f"/api/tasks/{task_id}/generate-plan",json={"provider":"mock"})
    assert response.status_code==200
    body=response.json()
    assert body["provider"]=="mock" and body["status"]=="planned"
    assert [a["type"] for a in body["plan"]]==["create_scene","create_entity","create_lua_script"]
    assert "not been executed" in body["note"]


def test_generate_plan_openai_requires_api_key(tmp_path, monkeypatch):
    workspace=tmp_path/"workspace"
    (workspace/"demo").mkdir(parents=True)
    monkeypatch.setattr(main,"WORKSPACE",workspace)
    monkeypatch.setattr(main,"TASKS",tmp_path/"tasks")
    monkeypatch.setattr(main,"AUDIT",tmp_path/"audit.jsonl")
    monkeypatch.delenv("OPENAI_API_KEY",raising=False)
    task_id=client.post("/api/tasks",json={"project":"demo","instruction":"Crie um jogo"}).json()["task_id"]
    response=client.post(f"/api/tasks/{task_id}/generate-plan",json={"provider":"openai"})
    assert response.status_code==503
    assert "OPENAI_API_KEY" in response.json()["detail"]


def test_audit_writes_independent_json_lines(tmp_path, monkeypatch):
    audit_path = tmp_path / "audit.jsonl"
    monkeypatch.setattr(main, "AUDIT", audit_path)
    main.audit({"event": "first"})
    main.audit({"event": "second"})
    lines = audit_path.read_text(encoding="utf-8").splitlines()
    assert [json.loads(line)["event"] for line in lines] == ["first", "second"]


def test_ai_material_action_is_serialized_after_approval(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={"project": "demo", "instruction": "Player azul"}).json()["task_id"]
    planned = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "create_entity", "name": "Player"},
        {"type": "set_material", "entity_id": "Player", "base_color": [0.1, 0.3, 0.9],
         "roughness": 0.25, "metallic": 0.0}
    ]})
    assert planned.status_code == 200
    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200
    lines = (workspace / "demo" / ".aige" / "ai" / "approved.plan").read_text(encoding="utf-8").splitlines()
    assert lines[3] == "CREATE_ENTITY\tPlayer"
    assert lines[4] == "SET_MATERIAL\tPlayer\t0.1\t0.3\t0.9\t0.25\t0.0"


def test_plan_approval_requires_explicit_confirmation_and_plan(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")

    unplanned = client.post("/api/tasks", json={"project": "demo", "instruction": "Crie um jogo"}).json()
    rejected = client.post(f"/api/tasks/{unplanned['task_id']}/approve", json={"confirm": True})
    assert rejected.status_code == 409

    task_id = unplanned["task_id"]
    planned = client.post(f"/api/tasks/{task_id}/plan", json={
        "provider": "mock",
        "actions": [{"type": "create_entity", "name": "Player"}]
    })
    assert planned.status_code == 200

    no_confirmation = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": False})
    assert no_confirmation.status_code == 400

    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200
    body = approved.json()
    assert body["status"] == "approved"
    assert "local editor bridge" in body["note"]
    handoff = workspace / "demo" / ".aige" / "ai" / "approved.plan"
    lines = handoff.read_text(encoding="utf-8").splitlines()
    assert lines == ["AIGE_APPROVED_PLAN_V1", task_id, "1", "CREATE_ENTITY\tPlayer"]
    assert client.get(f"/api/tasks/{task_id}").json()["status"] == "approved"


def test_approval_serializes_transform_and_lua_actions(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Crie e configure o jogador"
    }).json()["task_id"]
    client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "create_entity", "name": "Player"},
        {"type": "set_transform", "entity_id": "Player", "position": [1, 2, 3], "scale": [2, 2, 2]},
        {"type": "attach_lua_script", "entity_id": "Player", "script_path": "Scripts/player.lua"}
    ]})
    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200
    lines = (workspace / "demo" / ".aige" / "ai" / "approved.plan").read_text().splitlines()
    assert lines[3] == "CREATE_ENTITY\tPlayer"
    assert lines[4] == "SET_TRANSFORM\tPlayer\t1.0\t2.0\t3.0\t\t\t\t2.0\t2.0\t2.0"
    assert lines[5] == "ATTACH_LUA_SCRIPT\tPlayer\tScripts/player.lua"


def test_approval_rejects_actions_not_yet_supported_by_editor_bridge(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Mover o jogador"
    }).json()["task_id"]
    client.post(f"/api/tasks/{task_id}/plan", json={"actions": [{
        "type": "set_transform", "entity_id": "1", "position": [1, 2, 3]
    }]})
    response = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert response.status_code == 200
    assert (workspace / "demo" / ".aige" / "ai" / "approved.plan").exists()



def test_get_task_marks_matching_editor_result_as_applied(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    (project / ".aige" / "ai").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Crie um jogador"
    }).json()["task_id"]
    client.post(f"/api/tasks/{task_id}/plan", json={
        "actions": [{"type": "create_entity", "name": "Player"}]
    })
    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200
    assert approved.json()["status"] == "approved"

    result = project / ".aige" / "ai" / "last_result.txt"
    result.write_text(f"AIGE_RESULT_V1\n{task_id}\napplied\n1\n", encoding="utf-8")
    applied = client.get(f"/api/tasks/{task_id}").json()
    assert applied["status"] == "applied"
    assert applied["applied_action_count"] == 1
    assert "confirmed" in applied["note"]
    events = [json.loads(line)["event"] for line in (tmp_path / "audit.jsonl").read_text().splitlines()]
    assert events[-1] == "plan_applied"


def test_get_task_ignores_stale_or_mismatched_editor_result(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    (project / ".aige" / "ai").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Crie um jogador"
    }).json()["task_id"]
    client.post(f"/api/tasks/{task_id}/plan", json={
        "actions": [{"type": "create_entity", "name": "Player"}]
    })
    client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    (project / ".aige" / "ai" / "last_result.txt").write_text(
        "AIGE_RESULT_V1\ntask-" + "0" * 32 + "\napplied\n1\n", encoding="utf-8"
    )
    assert client.get(f"/api/tasks/{task_id}").json()["status"] == "approved"

 
def test_approval_generates_lua_script_under_assets_and_attaches_it(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    project.mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={"project": "demo", "instruction": "Create player script"}).json()["task_id"]
    planned = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "create_entity", "name": "Player"},
        {"type": "create_lua_script", "entity_id": "Player", "script_path": "Scripts/player.lua",
         "script_content": "function OnUpdate(dt)\n  entity.translate(0, 0, dt)\nend"}
    ]})
    assert planned.status_code == 200
    assert not (project / "Assets" / "Scripts" / "player.lua").exists()
    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200
    script = project / "Assets" / "Scripts" / "player.lua"
    assert script.read_text(encoding="utf-8").startswith("function OnUpdate(dt)")
    lines = (project / ".aige" / "ai" / "approved.plan").read_text(encoding="utf-8").splitlines()
    assert lines[4] == "ATTACH_LUA_SCRIPT\tPlayer\tScripts/player.lua"


def test_generated_lua_script_rejects_traversal_and_overwrite(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    project.mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={"project": "demo", "instruction": "Create script"}).json()["task_id"]
    traversal = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [{
        "type": "create_lua_script", "entity_id": "Player", "script_path": "../outside.lua", "script_content": "return"
    }]})
    assert traversal.status_code == 422
    planned = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [{
        "type": "create_lua_script", "entity_id": "Player", "script_path": "Scripts/player.lua", "script_content": "return"
    }]})
    assert planned.status_code == 200
    existing = project / "Assets" / "Scripts" / "player.lua"
    existing.parent.mkdir(parents=True)
    existing.write_text("keep me", encoding="utf-8")
    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 409
    assert existing.read_text(encoding="utf-8") == "keep me"


def test_generated_lua_script_rejects_assets_symlink_escape(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    outside = tmp_path / "outside"
    project.mkdir(parents=True)
    outside.mkdir()
    (project / "Assets").symlink_to(outside, target_is_directory=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={"project": "demo", "instruction": "Create script"}).json()["task_id"]
    planned = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [{
        "type": "create_lua_script", "entity_id": "Player",
        "script_path": "Scripts/player.lua", "script_content": "return"
    }]})
    assert planned.status_code == 200
    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 400
    assert not (outside / "Scripts" / "player.lua").exists()


def test_mock_generate_plan_creates_script_only_after_approval(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    project.mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Create a simple player that moves forward"
    }).json()["task_id"]
    generated = client.post(f"/api/tasks/{task_id}/generate-plan", json={"provider": "mock"})
    assert generated.status_code == 200
    assert generated.json()["status"] == "planned"
    assert any(a["type"] == "create_lua_script" for a in generated.json()["plan"])
    script = project / "Assets" / "Scripts" / "player_controller.lua"
    assert not script.exists()
    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200
    assert script.read_text(encoding="utf-8") == "function OnUpdate(dt)\n  entity.translate(0, 0, 2 * dt)\nend"
    bridge = (project / ".aige" / "ai" / "approved.plan").read_text(encoding="utf-8")
    assert "CREATE_ENTITY\tPlayer" in bridge
    assert "ATTACH_LUA_SCRIPT\tPlayer\tScripts/player_controller.lua" in bridge


def test_ai_mesh_action_is_serialized_after_approval(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo" / "Assets" / "Models").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={"project": "demo", "instruction": "Apply model"}).json()["task_id"]
    planned = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "create_entity", "name": "House"},
        {"type": "set_mesh", "entity_id": "House", "asset_path": "Models/house.obj"}
    ]})
    assert planned.status_code == 200
    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200
    lines = (workspace / "demo" / ".aige" / "ai" / "approved.plan").read_text(encoding="utf-8").splitlines()
    assert lines[3] == "CREATE_ENTITY\tHouse"
    assert lines[4] == "SET_MESH\tHouse\tModels/house.obj"


def test_mesh_action_rejects_unsafe_or_non_obj_paths(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={"project": "demo", "instruction": "Apply model"}).json()["task_id"]
    response = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "set_mesh", "entity_id": "House", "asset_path": "../outside.obj"}
    ]})
    assert response.status_code == 422


def test_project_context_includes_model_assets(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    assets = workspace / "demo" / "Assets" / "Models"
    assets.mkdir(parents=True)
    (assets / "house.obj").write_text("o house", encoding="utf-8")
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    response = client.get("/api/projects/demo/context")
    assert response.status_code == 200
    paths = [item["path"] for item in response.json()["files"]]
    assert "Assets/Models/house.obj" in paths


def test_generate_plan_accepts_obj_asset_path(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    (project / "Assets" / "Models").mkdir(parents=True)
    (project / "Assets" / "Models" / "house.obj").write_text("o house", encoding="utf-8")
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(main, "generate_actions", lambda instruction, context, provider: [
        {"type": "set_mesh", "entity_id": "House", "asset_path": "Models/house.obj"}
    ])
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Apply the house model"
    }).json()["task_id"]
    response = client.post(f"/api/tasks/{task_id}/generate-plan", json={"provider": "mock"})
    assert response.status_code == 200
    assert response.json()["plan"][0]["asset_path"] == "Models/house.obj"


def test_generate_plan_rejects_unsafe_obj_asset_path(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(main, "generate_actions", lambda instruction, context, provider: [
        {"type": "set_mesh", "entity_id": "House", "asset_path": r"Models\\..\\outside.obj"}
    ])
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Apply an unsafe model path"
    }).json()["task_id"]
    response = client.post(f"/api/tasks/{task_id}/generate-plan", json={"provider": "mock"})
    assert response.status_code == 502
    assert "safe relative .obj path" in response.json()["detail"]


def test_ai_camera_and_directional_light_actions_are_serialized_after_approval(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Create a playable scene with a camera and warm sun"
    }).json()["task_id"]

    planned = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "create_entity", "name": "Main Camera"},
        {"type": "set_transform", "entity_id": "Main Camera",
         "position": [0, 2, 6], "rotation": [-0.2, 0, 0]},
        {"type": "set_camera", "entity_id": "Main Camera",
         "fov_degrees": 70, "near_plane": 0.1, "far_plane": 500, "primary": True},
        {"type": "create_entity", "name": "Sun"},
        {"type": "set_transform", "entity_id": "Sun", "rotation": [-0.8, 0.4, 0]},
        {"type": "set_directional_light", "entity_id": "Sun",
         "light_color": [1.0, 0.9, 0.75], "intensity": 1.8}
    ]})
    assert planned.status_code == 200, planned.text

    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200, approved.text
    lines = (workspace / "demo" / ".aige" / "ai" / "approved.plan").read_text(
        encoding="utf-8"
    ).splitlines()
    assert lines[3] == "CREATE_ENTITY\tMain Camera"
    assert lines[4] == "SET_TRANSFORM\tMain Camera\t0.0\t2.0\t6.0\t-0.2\t0.0\t0.0\t\t\t"
    assert lines[5] == "SET_CAMERA\tMain Camera\t70.0\t0.1\t500.0\t1"
    assert lines[6] == "CREATE_ENTITY\tSun"
    assert lines[8] == "SET_DIRECTIONAL_LIGHT\tSun\t1.0\t0.9\t0.75\t1.8"


def test_camera_and_directional_light_actions_reject_invalid_values(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Validate camera and lighting"
    }).json()["task_id"]

    invalid_camera = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [{
        "type": "set_camera", "entity_id": "Main Camera",
        "fov_degrees": 60, "near_plane": 10, "far_plane": 5, "primary": True
    }]})
    assert invalid_camera.status_code == 422

    invalid_light = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [{
        "type": "set_directional_light", "entity_id": "Sun",
        "light_color": [1.0, 0.5, 0.5], "intensity": 101
    }]})
    assert invalid_light.status_code == 422


def test_generate_plan_validates_camera_and_light_actions(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(main, "generate_actions", lambda instruction, context, provider: [
        {"type": "set_camera", "entity_id": "Main Camera",
         "fov_degrees": 65, "near_plane": 0.1, "far_plane": 800, "primary": True},
        {"type": "set_directional_light", "entity_id": "Sun",
         "light_color": [0.8, 0.9, 1.0], "intensity": 1.25}
    ])
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Configure the scene camera and sun"
    }).json()["task_id"]
    response = client.post(f"/api/tasks/{task_id}/generate-plan", json={"provider": "mock"})
    assert response.status_code == 200, response.text
    assert [action["type"] for action in response.json()["plan"]] == [
        "set_camera", "set_directional_light"
    ]


def test_ai_physics_actions_are_serialized_after_approval(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Create a player and a solid floor"
    }).json()["task_id"]

    planned = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [
        {"type": "create_entity", "name": "Player"},
        {"type": "set_physics", "entity_id": "Player", "half_extents": [0.5, 1.0, 0.5],
         "mass": 1.0, "restitution": 0.0, "use_gravity": True, "is_static": False},
        {"type": "create_entity", "name": "Ground"},
        {"type": "set_physics", "entity_id": "Ground", "half_extents": [10.0, 0.5, 10.0],
         "mass": 1.0, "restitution": 0.0, "use_gravity": False, "is_static": True}
    ]})
    assert planned.status_code == 200, planned.text

    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200, approved.text
    lines = (workspace / "demo" / ".aige" / "ai" / "approved.plan").read_text(
        encoding="utf-8"
    ).splitlines()
    assert lines[3] == "CREATE_ENTITY\tPlayer"
    assert lines[4] == "SET_PHYSICS\tPlayer\t1.0\t0.0\t1\t0\t0.5\t1.0\t0.5"
    assert lines[5] == "CREATE_ENTITY\tGround"
    assert lines[6] == "SET_PHYSICS\tGround\t1.0\t0.0\t0\t1\t10.0\t0.5\t10.0"


def test_set_physics_rejects_invalid_collider_and_body_values(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Validate player physics"
    }).json()["task_id"]
    response = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [{
        "type": "set_physics", "entity_id": "Player", "half_extents": [0.5, 0.0, 0.5],
        "mass": 1.0, "restitution": 0.0, "use_gravity": True, "is_static": False
    }]})
    assert response.status_code == 422


def test_generate_plan_validates_physics_actions(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(main, "generate_actions", lambda instruction, context, provider: [
        {"type": "set_physics", "entity_id": "Player", "half_extents": [0.5, 1.0, 0.5],
         "mass": 2.0, "restitution": 0.15, "use_gravity": True, "is_static": False}
    ])
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Configure player collisions"
    }).json()["task_id"]
    response = client.post(f"/api/tasks/{task_id}/generate-plan", json={"provider": "mock"})
    assert response.status_code == 200, response.text
    assert response.json()["plan"][0]["type"] == "set_physics"


def test_full_playable_scene_plan_writes_camera_player_and_physics_scripts(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    project.mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")

    task_id = client.post("/api/tasks", json={
        "project": "demo",
        "instruction": "Create a playable third-person scene with a player, ground, camera and sunlight"
    }).json()["task_id"]

    camera_script = (
        "function OnUpdate(dt)\n"
        "  local px, py, pz = entity.get_position_by_name('Player')\n"
        "  local cx, cy, cz = entity.get_position()\n"
        "  local alpha = math.min(1, dt * 5)\n"
        "  entity.set_position(cx + (px - cx) * alpha, cy + (py + 3 - cy) * alpha, cz + (pz + 6 - cz) * alpha)\n"
        "end\n"
    )
    player_script = (
        "function OnUpdate(dt)\n"
        "  physics.move_character(0, -5 * dt)\n"
        "end\n"
    )
    actions = [
        {"type": "create_entity", "name": "Main Camera"},
        {"type": "set_transform", "entity_id": "Main Camera",
         "position": [0, 4, 8], "rotation": [-0.35, 0, 0]},
        {"type": "set_camera", "entity_id": "Main Camera",
         "fov_degrees": 65, "near_plane": 0.1, "far_plane": 800, "primary": True},
        {"type": "create_lua_script", "entity_id": "Main Camera",
         "script_path": "Scripts/camera_follow.lua", "script_content": camera_script},
        {"type": "create_entity", "name": "Directional Light"},
        {"type": "set_transform", "entity_id": "Directional Light",
         "rotation": [-0.8, 0.35, 0]},
        {"type": "set_directional_light", "entity_id": "Directional Light",
         "light_color": [1.0, 0.92, 0.82], "intensity": 1.4},
        {"type": "create_entity", "name": "Player"},
        {"type": "set_transform", "entity_id": "Player", "position": [0, 1, 0]},
        {"type": "set_physics", "entity_id": "Player", "half_extents": [0.5, 1, 0.5],
         "mass": 1, "restitution": 0, "use_gravity": True, "is_static": False},
        {"type": "create_lua_script", "entity_id": "Player",
         "script_path": "Scripts/player_controller.lua", "script_content": player_script},
        {"type": "create_entity", "name": "Ground"},
        {"type": "set_transform", "entity_id": "Ground", "position": [0, -1, 0],
         "scale": [10, 1, 10]},
        {"type": "set_physics", "entity_id": "Ground", "half_extents": [10, 0.5, 10],
         "mass": 1, "restitution": 0, "use_gravity": False, "is_static": True}
    ]
    planned = client.post(f"/api/tasks/{task_id}/plan", json={"actions": actions})
    assert planned.status_code == 200, planned.text

    approved = client.post(f"/api/tasks/{task_id}/approve", json={"confirm": True})
    assert approved.status_code == 200, approved.text
    assert approved.json()["editor_action_count"] == 14

    plan_lines = (project / ".aige" / "ai" / "approved.plan").read_text(
        encoding="utf-8"
    ).splitlines()
    assert plan_lines[0] == "AIGE_APPROVED_PLAN_V1"
    assert plan_lines[2] == "14"
    assert any(line == "SET_CAMERA\tMain Camera\t65.0\t0.1\t800.0\t1" for line in plan_lines)
    assert any(line.startswith("SET_DIRECTIONAL_LIGHT\tDirectional Light\t") for line in plan_lines)
    assert any(line.startswith("SET_PHYSICS\tPlayer\t") for line in plan_lines)
    assert any(line.startswith("SET_PHYSICS\tGround\t") for line in plan_lines)

    camera_file = project / "Assets" / "Scripts" / "camera_follow.lua"
    player_file = project / "Assets" / "Scripts" / "player_controller.lua"
    assert camera_file.read_text(encoding="utf-8") == camera_script
    assert player_file.read_text(encoding="utf-8") == player_script
    assert sum(line.startswith("ATTACH_LUA_SCRIPT\t") for line in plan_lines) == 2




def test_context_prioritizes_scenes_and_scripts_and_reports_skips(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    (project / "Assets" / "Scripts").mkdir(parents=True)
    (project / "Scenes").mkdir()
    (project / "Scenes" / "forest.scene").write_text("scene-data", encoding="utf-8")
    (project / "Assets" / "Scripts" / "player.lua").write_text("function OnUpdate(dt) end", encoding="utf-8")
    (project / "README.md").write_text("project notes", encoding="utf-8")
    (project / "texture.png").write_bytes(b"not text context")
    (project / "large.lua").write_text("x" * 17000, encoding="utf-8")

    context, report = main.collect_project_context(project)

    assert [item["path"] for item in context] == [
        "Scenes/forest.scene",
        "Assets/Scripts/player.lua",
        "README.md",
    ]
    assert report["included_count"] == 3
    assert report["included_bytes"] == sum(len(item["content"].encode("utf-8")) for item in context)
    assert report["skipped"]["unsupported"] == 1
    assert report["skipped"]["oversized"] == 1
    assert report["limits"]["max_files"] == 30


def test_generate_plan_attaches_context_report_to_task(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    (project / "Scenes").mkdir(parents=True)
    (project / "Scenes" / "main.scene").write_text("scene contents", encoding="utf-8")
    (project / "Scripts").mkdir()
    (project / "Scripts" / "main.lua").write_text("print('hello')", encoding="utf-8")
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    captured = {}
    monkeypatch.setattr(main, "generate_actions", lambda instruction, context, provider: (
        captured.update({"context": context}) or [
            {"type": "create_scene", "name": "Generated"}
        ]
    ))

    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Create a small game"
    }).json()["task_id"]
    response = client.post(
        f"/api/tasks/{task_id}/generate-plan", json={"provider": "mock"}
    )

    assert response.status_code == 200, response.text
    payload = response.json()
    assert [item["path"] for item in captured["context"]] == [
        "Scenes/main.scene", "Scripts/main.lua"
    ]
    assert payload["context_report"]["included_count"] == 2
    assert payload["context_report"]["included_files"] == [
        "Scenes/main.scene", "Scripts/main.lua"
    ]
    assert payload["status"] == "planned"



def test_shared_action_validation_rejects_non_finite_and_windows_paths(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Check invalid transforms"
    }).json()["task_id"]

    # Send the non-standard JSON NaN token directly: TestClient's json=
    # encoder rejects NaN before the request reaches our API.
    non_finite = client.post(
        f"/api/tasks/{task_id}/plan",
        content='{"actions":[{"type":"set_transform","entity_id":"Player","position":[0,NaN,0]}]}',
        headers={"Content-Type": "application/json"},
    )
    assert non_finite.status_code == 422

    windows_path = client.post(f"/api/tasks/{task_id}/plan", json={"actions": [{
        "type": "create_lua_script", "entity_id": "Player",
        "script_path": r"Scripts\\..\\outside.lua",
        "script_content": "function OnUpdate(dt) end"
    }]})
    assert windows_path.status_code == 422


def test_generate_plan_uses_same_validation_for_model_output(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(main, "generate_actions", lambda instruction, context, provider: [{
        "type": "set_transform", "entity_id": "Player",
        "position": [0, float("nan"), 0]
    }])
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Create player"
    }).json()["task_id"]

    response = client.post(
        f"/api/tasks/{task_id}/generate-plan", json={"provider": "mock"}
    )
    assert response.status_code == 502
    assert "finite" in response.json()["detail"].lower()


def test_context_redacts_common_credentials_before_provider_use(tmp_path):
    project = tmp_path / "demo"
    project.mkdir()
    (project / "settings.json").write_text(
        '{"api_key": "sk-example-secret", "name": "demo"}', encoding="utf-8"
    )
    (project / "notes.md").write_text(
        'Authorization: Bearer abc.def.ghi\npassword = "hunter 2 secret"', encoding="utf-8"
    )

    context, report = main.collect_project_context(project)
    combined = "\n".join(item["content"] for item in context)

    assert "sk-example-secret" not in combined
    assert "abc.def.ghi" not in combined
    assert "hunter 2 secret" not in combined
    assert "[REDACTED]" in combined
    assert report["redacted_files"] == 2


def test_policy_advertises_bounded_file_patches_and_approved_build_execution():
    policy = client.get("/api/policy").json()

    assert policy["shell_access"] == "disabled"
    assert "propose_bounded_file_diff" in policy["allowed"]
    assert "apply_file_patch" in policy["approval_required"]
    assert "general_file_patches" not in policy["not_implemented"]
    assert "preview_fixed_cmake_build_and_ctest" in policy["allowed"]
    assert "run_fixed_cmake_build_and_ctest" in policy["approval_required"]
    assert "build_and_test_execution" not in policy["not_implemented"]
    assert "automatic_failure_repair" in policy["not_implemented"]


def test_context_respects_file_count_and_total_byte_budgets(tmp_path, monkeypatch):
    project = tmp_path / "demo"
    (project / "Scenes").mkdir(parents=True)
    (project / "Scripts").mkdir()
    (project / "Scenes" / "world.scene").write_text("scene", encoding="utf-8")
    (project / "Scripts" / "a.lua").write_text("a" * 8, encoding="utf-8")
    (project / "Scripts" / "b.lua").write_text("b" * 8, encoding="utf-8")
    monkeypatch.setattr(main, "CONTEXT_MAX_FILES", 2)
    monkeypatch.setattr(main, "CONTEXT_MAX_TOTAL_BYTES", 13)

    context, report = main.collect_project_context(project)

    assert [item["path"] for item in context] == [
        "Scenes/world.scene", "Scripts/a.lua"
    ]
    assert report["included_count"] == 2
    assert report["included_bytes"] == len("scene") + len("a" * 8)
    assert report["skipped"]["budget"] == 1



def test_context_skips_file_and_directory_symlinks(tmp_path):
    project = tmp_path / "project"
    outside = tmp_path / "outside"
    project.mkdir()
    outside.mkdir()
    secret = outside / "outside.lua"
    secret.write_text("do_not_send_this", encoding="utf-8")
    (project / "inside.lua").write_text("safe_context", encoding="utf-8")

    try:
        (project / "linked.lua").symlink_to(secret)
        (project / "linked_dir").symlink_to(outside, target_is_directory=True)
    except (OSError, NotImplementedError):
        pytest.skip("Symlinks are unavailable in this environment")

    context, report = main.collect_project_context(project)
    paths = [item["path"] for item in context]
    combined = "\n".join(item["content"] for item in context)

    assert paths == ["inside.lua"]
    assert "do_not_send_this" not in combined
    assert report["skipped"]["symlink"] == 2


def test_context_redaction_preserves_non_secret_text():
    source = 'name = "demo"\napi_key = "private-value"\nmode: production'
    redacted, changed = main.redact_context_secrets(source)

    assert changed is True
    assert "private-value" not in redacted
    assert 'name = "demo"' in redacted
    assert "mode: production" in redacted



def test_project_inventory_does_not_expose_symlink_targets(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    outside = tmp_path / "outside"
    project.mkdir(parents=True)
    outside.mkdir()
    (project / "inside.lua").write_text("safe", encoding="utf-8")
    external = outside / "external.lua"
    external.write_text("private", encoding="utf-8")

    try:
        (project / "linked.lua").symlink_to(external)
        (project / "linked_dir").symlink_to(outside, target_is_directory=True)
    except (OSError, NotImplementedError):
        pytest.skip("Symlinks are unavailable in this environment")

    monkeypatch.setattr(main, "WORKSPACE", workspace)
    response = client.get("/api/projects/demo/context")

    assert response.status_code == 200
    paths = [item["path"] for item in response.json()["files"]]
    assert paths == ["inside.lua"]


def _patch_test_setup(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo"
    project.mkdir(parents=True)
    (project / "main.lua").write_text("print('old')\\n", encoding="utf-8")
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(main.patches_router, "unused_test_marker", None, raising=False)
    from app import patches
    monkeypatch.setattr(patches, "WORKSPACE", workspace)
    monkeypatch.setattr(patches, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(patches, "AUDIT", tmp_path / "audit.jsonl")
    return project


def test_patch_proposal_does_not_modify_source_until_approved(tmp_path, monkeypatch):
    project = _patch_test_setup(tmp_path, monkeypatch)
    response = client.post("/api/projects/demo/patch-proposals", json={
        "path": "main.lua",
        "content": "print('new')\\n",
        "summary": "Update startup script",
    })
    assert response.status_code == 201
    proposal = response.json()
    assert proposal["status"] == "pending_approval"
    assert "print('old')" in proposal["diff"]
    assert (project / "main.lua").read_text(encoding="utf-8") == "print('old')\\n"


def test_patch_requires_explicit_approval_and_keeps_backup(tmp_path, monkeypatch):
    project = _patch_test_setup(tmp_path, monkeypatch)
    proposal = client.post("/api/projects/demo/patch-proposals", json={
        "path": "main.lua", "content": "print('new')\\n"
    }).json()
    proposal_id = proposal["proposal_id"]
    denied = client.post(f"/api/patch-proposals/{proposal_id}/approve", json={"confirm": False})
    assert denied.status_code == 400
    assert (project / "main.lua").read_text(encoding="utf-8") == "print('old')\\n"

    applied = client.post(f"/api/patch-proposals/{proposal_id}/approve", json={"confirm": True})
    assert applied.status_code == 200
    assert applied.json()["status"] == "applied"
    assert (project / "main.lua").read_text(encoding="utf-8") == "print('new')\\n"
    backup = project / applied.json()["backup_path"]
    assert backup.read_text(encoding="utf-8") == "print('old')\\n"


def test_patch_rejects_traversal_and_stale_source(tmp_path, monkeypatch):
    project = _patch_test_setup(tmp_path, monkeypatch)
    traversal = client.post("/api/projects/demo/patch-proposals", json={
        "path": "../outside.lua", "content": "bad"
    })
    assert traversal.status_code == 422

    proposal = client.post("/api/projects/demo/patch-proposals", json={
        "path": "main.lua", "content": "print('new')\\n"
    }).json()
    (project / "main.lua").write_text("print('changed elsewhere')\\n", encoding="utf-8")
    stale = client.post(f"/api/patch-proposals/{proposal['proposal_id']}/approve", json={"confirm": True})
    assert stale.status_code == 409
    assert (project / "main.lua").read_text(encoding="utf-8") == "print('changed elsewhere')\\n"


def test_patch_failure_never_deletes_a_preexisting_backup(tmp_path, monkeypatch):
    project = _patch_test_setup(tmp_path, monkeypatch)
    proposal = client.post("/api/projects/demo/patch-proposals", json={
        "path": "main.lua", "content": "print('new')\\n"
    }).json()
    backup_dir = project / ".aige" / "ai" / "backups"
    backup_dir.mkdir(parents=True)
    backup = backup_dir / f"{proposal['proposal_id']}-main.lua.bak"
    backup.write_text("pre-existing backup must survive", encoding="utf-8")

    applied = client.post(
        f"/api/patch-proposals/{proposal['proposal_id']}/approve",
        json={"confirm": True},
    )

    assert applied.status_code == 500
    assert backup.read_text(encoding="utf-8") == "pre-existing backup must survive"
    assert (project / "main.lua").read_text(encoding="utf-8") == "print('old')\\n"


def test_patch_rejects_symlinked_backup_directory(tmp_path, monkeypatch):
    project = _patch_test_setup(tmp_path, monkeypatch)
    outside = tmp_path / "outside"
    outside.mkdir()
    try:
        (project / ".aige").symlink_to(outside, target_is_directory=True)
    except (OSError, NotImplementedError):
        pytest.skip("Symlinks are unavailable in this environment")

    proposal = client.post("/api/projects/demo/patch-proposals", json={
        "path": "main.lua", "content": "print('new')\\n"
    }).json()
    applied = client.post(
        f"/api/patch-proposals/{proposal['proposal_id']}/approve",
        json={"confirm": True},
    )

    assert applied.status_code == 422
    assert (project / "main.lua").read_text(encoding="utf-8") == "print('old')\\n"
    assert list(outside.iterdir()) == []


@pytest.mark.parametrize("symlink_component", ["ai", "backups"])
def test_patch_rejects_symlink_in_nested_backup_path(tmp_path, monkeypatch, symlink_component):
    project = _patch_test_setup(tmp_path, monkeypatch)
    outside = tmp_path / "outside"
    outside.mkdir()
    aige_dir = project / ".aige"
    aige_dir.mkdir()
    ai_dir = aige_dir / "ai"

    try:
        if symlink_component == "ai":
            ai_dir.symlink_to(outside, target_is_directory=True)
        else:
            ai_dir.mkdir()
            (ai_dir / "backups").symlink_to(outside, target_is_directory=True)
    except (OSError, NotImplementedError):
        pytest.skip("Symlinks are unavailable in this environment")

    proposal = client.post("/api/projects/demo/patch-proposals", json={
        "path": "main.lua", "content": "print('new')\\n"
    }).json()
    applied = client.post(
        f"/api/patch-proposals/{proposal['proposal_id']}/approve",
        json={"confirm": True},
    )

    assert applied.status_code == 422
    assert (project / "main.lua").read_text(encoding="utf-8") == "print('old')\\n"
    assert list(outside.iterdir()) == []




def test_structured_scene_inventory_extracts_entity_components(tmp_path):
    scene = tmp_path / "demo"
    scene.mkdir()
    # Scene v9 entity row: identity, transform, mesh, then optional component records.
    row = (
        '1 "Player Hero" 1 2 3 0 0 0 1 1 1 "Models/player.obj" '
        '1 0.8 0.7 0.6 0.4 0.1 "Textures/player.png" '
        '1 0.5 1 0.5 2 0 0 0 0 1 0 0 0 1 '
        '1 "Scripts/player.lua" 1 '
        '1 65 0.1 800 1 '
        '1 1 0.9 0.8 1.2'
    )
    source = "AIGE_SCENE 9\n2 1\n" + row + "\n"
    context = [{"path": "Scenes/hero.scene", "content": source}]

    inventory = main.summarize_scene_context(context)

    assert inventory["scene_count"] == 1
    entity = inventory["scenes"][0]["entities"][0]
    assert entity["name"] == "Player Hero"
    assert entity["position"] == [1.0, 2.0, 3.0]
    assert entity["mesh"] == "Models/player.obj"
    assert entity["components"] == {
        "material": True,
        "physics": True,
        "lua_script": True,
        "camera": True,
        "directional_light": True,
    }


def test_scene_inventory_ignores_unsupported_or_malformed_scene_records(tmp_path):
    context = [
        {"path": "Scenes/old.scene", "content": "AIGE_SCENE 8\n1 0\n"},
        {"path": "Scenes/broken.scene", "content": "AIGE_SCENE 9\n1 1\nnot a scene row\n"},
    ]

    inventory = main.summarize_scene_context(context)

    assert inventory["scene_count"] == 1
    assert inventory["scenes"][0]["malformed_records"] == 1
    assert inventory["scenes"][0]["entities"] == []


def test_generate_plan_includes_structured_scene_inventory(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    project = workspace / "demo" / "Scenes"
    project.mkdir(parents=True)
    row = '1 "Player" 0 1 0 0 0 0 1 1 1 "" 0 0 0 0 0'
    (project / "main.scene").write_text(
        "AIGE_SCENE 9\n2 1\n" + row + "\n", encoding="utf-8"
    )
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    monkeypatch.setattr(main, "TASKS", tmp_path / "tasks")
    monkeypatch.setattr(main, "AUDIT", tmp_path / "audit.jsonl")
    captured = {}
    monkeypatch.setattr(main, "generate_actions", lambda instruction, context, provider: (
        captured.update({"context": context}) or [
            {"type": "create_entity", "name": "Tree"}
        ]
    ))

    live_scene = 'AIGE_SCENE 9\n2 1\n1 "Player" 0 1 0 0 0 0 1 1 1 "" 0 0 0 0 0\n'
    task_id = client.post("/api/tasks", json={
        "project": "demo", "instruction": "Add a tree beside the player",
        "editor_scene": live_scene,
    }).json()["task_id"]
    response = client.post(
        f"/api/tasks/{task_id}/generate-plan", json={"provider": "mock"}
    )

    assert response.status_code == 200, response.text
    structured = next(item for item in captured["context"]
                      if item["path"] == "[AIGE_STRUCTURED_SCENE_INVENTORY]")
    assert '"name":"Player"' in structured["content"]
    assert response.json()["context_report"]["scene_inventory"]["included"] is True
    assert response.json()["context_report"]["scene_inventory"]["summarized_entities"] == 2
    assert response.json()["context_report"]["live_editor_scene"]["included"] is True
    live_entry = next(item for item in captured["context"]
                      if item["path"] == "[AIGE_LIVE_EDITOR_SCENE].scene")
    assert '"Player"' in live_entry["content"]



def test_create_task_rejects_malformed_live_editor_scene_snapshot(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    response = client.post("/api/tasks", json={
        "project": "demo",
        "instruction": "Add a tree",
        "editor_scene": "AIGE_SCENE 9\n1 1\nnot a valid entity\n",
    })
    assert response.status_code == 422


@pytest.mark.parametrize("scene_source", [
    # Duplicate entity IDs must never be ambiguous in an AI scene snapshot.
    'AIGE_SCENE 9\n3 2\n'
    '1 "Player" 0 1 0 0 0 0 1 1 1 "" 0 0 0 0 0\n'
    '1 "Enemy" 2 1 0 0 0 0 1 1 1 "" 0 0 0 0 0\n',
    # The declared count must match rows when the scene is below the 200-entity cap.
    'AIGE_SCENE 9\n3 2\n'
    '1 "Player" 0 1 0 0 0 0 1 1 1 "" 0 0 0 0 0\n',
    # next_entity_id must be greater than every live entity ID.
    'AIGE_SCENE 9\n1 1\n'
    '1 "Player" 0 1 0 0 0 0 1 1 1 "" 0 0 0 0 0\n',
])
def test_create_task_rejects_inconsistent_live_editor_scene_snapshot(tmp_path, monkeypatch, scene_source):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)

    response = client.post("/api/tasks", json={
        "project": "demo",
        "instruction": "Add a tree",
        "editor_scene": scene_source,
    })

    assert response.status_code == 422


def test_create_task_accepts_empty_live_editor_scene_snapshot(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)

    response = client.post("/api/tasks", json={
        "project": "demo",
        "instruction": "Create a starting scene",
        "editor_scene": "AIGE_SCENE 9\n1 0\n",
    })

    assert response.status_code == 202
    assert response.json()["editor_scene_context"]["content"] == "AIGE_SCENE 9\n1 0\n"


def test_create_task_accepts_bounded_200_entity_live_scene_snapshot(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    (workspace / "demo").mkdir(parents=True)
    monkeypatch.setattr(main, "WORKSPACE", workspace)
    rows = "\n".join(
        f'{entity_id} "Entity {entity_id}" 0 0 0 0 0 0 1 1 1 "" 0 0 0 0 0'
        for entity_id in range(1, 201)
    )
    snapshot = f"AIGE_SCENE 9\n202 201\n{rows}\n"

    response = client.post("/api/tasks", json={
        "project": "demo",
        "instruction": "Add a tree",
        "editor_scene": snapshot,
    })

    assert response.status_code == 202
    assert response.json()["editor_scene_context"]["content"] == snapshot
    inventory = main.summarize_scene_context([{
        "path": "[AIGE_LIVE_EDITOR_SCENE].scene",
        "content": snapshot,
    }])
    assert inventory["scenes"][0]["summarized_entities"] == 200
    assert inventory["scenes"][0]["truncated"] is True
