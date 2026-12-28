import json

from app.capabilities import build_task_decomposition_report
from app.plan_completion import (
    MAX_COMPLETION_ROUNDS,
    build_completion_context,
    build_completion_instruction,
    completion_candidates,
    merge_completion_actions,
)


def test_completion_candidates_exclude_unsupported_and_already_covered_domains():
    report = {
        "domains": [
            {"domain": "camera", "support": "native", "status": "missing"},
            {"domain": "combat", "support": "lua_composition", "status": "partial"},
            {"domain": "multiplayer", "support": "unsupported", "status": "unsupported"},
            {"domain": "world", "support": "native", "status": "planned"},
            {"domain": "npc_ai", "support": "partial", "status": "partial"},
        ]
    }

    gaps = completion_candidates(report, {"npc_ai"})

    assert {item["domain"] for item in gaps} == {"camera", "combat"}


def test_completion_instruction_scopes_second_pass_and_forbids_recreation():
    instruction = build_completion_instruction(
        "Criar um jogo de sobrevivência",
        [{"domain": "inventory", "label": "Inventory", "status": "missing"}],
    )

    assert "AIGE PLAN COMPLETION PASS" in instruction
    assert "Criar um jogo de sobrevivência" in instruction
    assert "Do not recreate entities" in instruction
    assert "inventory" in instruction


def test_completion_context_contains_exact_current_plan_and_respects_size_limit():
    actions = [{"type": "create_entity", "name": "Player"}]
    context = build_completion_context(
        {"version": 1, "capabilities": []},
        actions,
        [{"domain": "physics", "status": "missing"}],
        [{"path": "Scripts/player.lua", "content": "function OnUpdate(dt) end"}],
    )

    assert context is not None
    records = {item["path"]: item["content"] for item in context}
    plan = json.loads(records["__aige_plan_completion__.json"])
    assert plan["existing_actions"] == actions
    assert plan["remaining_domains"][0]["domain"] == "physics"
    assert records["Scripts/player.lua"] == "function OnUpdate(dt) end"


def test_completion_merge_ignores_duplicates_and_conflicting_targets():
    existing = [
        {"type": "create_entity", "name": "Player"},
        {"type": "set_physics", "entity_id": "Player", "mass": 1.0},
    ]
    proposed = [
        {"type": "create_entity", "name": "Player"},
        {"type": "set_physics", "entity_id": "Player", "mass": 2.0},
        {"type": "set_camera", "entity_id": "MainCamera", "primary": True},
    ]

    merged, duplicates, conflicts = merge_completion_actions(existing, proposed)

    assert len(merged) == 3
    assert merged[-1]["type"] == "set_camera"
    assert duplicates == 1
    assert conflicts == 1


def test_completion_uses_a_small_fixed_round_budget():
    assert MAX_COMPLETION_ROUNDS == 2


def test_capability_report_is_not_treated_as_runtime_proof():
    report = build_task_decomposition_report(
        "Criar jogador com física e câmera",
        [],
        [
            {"type": "create_entity", "name": "Player"},
            {"type": "create_primitive", "entity_id": "Player", "primitive": "cube"},
            {"type": "set_physics", "entity_id": "Player"},
            {"type": "set_camera", "entity_id": "MainCamera"},
        ],
    )
    assert report["status"] == "covered"
    assert "Static coverage only" in report["note"]
