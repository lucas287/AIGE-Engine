import pytest

from app.capabilities import build_task_decomposition_report


@pytest.mark.parametrize(
    "instruction",
    [
        "Quero coletar recursos na floresta",
        "Adicionar madeira para colher",
        "Criar pontos de mineração de minério",
        "Implementar coleta de recursos",
    ],
)
def test_portuguese_resource_requests_are_classified_as_gathering(instruction):
    report = build_task_decomposition_report(instruction, [], [])

    gathering = [item for item in report["domains"] if item["domain"] == "gathering"]
    assert len(gathering) == 1
    assert gathering[0]["status"] == "scriptable"
    assert not any(item["domain"] == "assets" for item in report["domains"])


def test_portuguese_gathering_plan_requires_interaction_and_item_transfer_evidence():
    actions = [
        {"type": "set_interactable", "entity_id": "WoodNode"},
        {
            "type": "create_lua_script",
            "entity_id": "WoodNode",
            "script_path": "Scripts/wood_node.lua",
            "script_content": (
                "function OnInteract(interactorId) "
                "entity.add_item_to(interactorId, 'wood', 3) end"
            ),
        },
    ]

    report = build_task_decomposition_report(
        "Criar recursos de madeira coletáveis",
        [],
        actions,
    )

    gathering = next(item for item in report["domains"] if item["domain"] == "gathering")
    assert gathering["status"] == "planned"
    assert gathering["action_types"] == ["create_lua_script", "set_interactable"]
    assert report["planned_domain_count"] == 1
    assert report["status"] == "covered"


def test_gathering_requires_interactable_and_script_on_same_entity():
    actions = [
        {"type": "set_interactable", "entity_id": "WoodNode"},
        {
            "type": "create_lua_script",
            "entity_id": "DifferentEntity",
            "script_path": "Scripts/wood_node.lua",
            "script_content": (
                "function OnInteract(interactorId) "
                "entity.add_item_to(interactorId, 'wood', 3) end"
            ),
        },
    ]

    report = build_task_decomposition_report(
        "Criar recursos de madeira coletáveis",
        [],
        actions,
    )

    gathering = next(item for item in report["domains"] if item["domain"] == "gathering")
    assert gathering["status"] == "partial"
    assert report["status"] == "review_required"


def test_gathering_requires_both_api_patterns_in_one_linked_script():
    actions = [
        {"type": "set_interactable", "entity_id": "WoodNode"},
        {
            "type": "create_lua_script",
            "entity_id": "WoodNode",
            "script_path": "Scripts/wood_interaction.lua",
            "script_content": "function OnInteract(interactorId) print('interact') end",
        },
        {
            "type": "create_lua_script",
            "entity_id": "WoodNode",
            "script_path": "Scripts/wood_transfer.lua",
            "script_content": "entity.add_item_to(interactorId, 'wood', 3)",
        },
    ]

    report = build_task_decomposition_report(
        "Criar recursos de madeira coletáveis",
        [],
        actions,
    )

    gathering = next(item for item in report["domains"] if item["domain"] == "gathering")
    assert gathering["status"] == "partial"



@pytest.mark.parametrize(
    "script_content",
    [
        "-- function OnInteract(interactorId) entity.add_item_to(interactorId, 'wood', 3)",
        'local documentation = "function OnInteract(interactorId) entity.add_item_to(interactorId, \'wood\', 3)"',
        "--[=[ function OnInteract(interactorId) ]=]\\n"
        "local note = [=[ entity.add_item_to(interactorId, 'wood', 3) ]=]",
    ],
)
def test_gathering_ignores_comments_and_strings_as_lua_evidence(script_content):
    actions = [
        {"type": "set_interactable", "entity_id": "WoodNode"},
        {
            "type": "create_lua_script",
            "entity_id": "WoodNode",
            "script_path": "Scripts/wood_node.lua",
            "script_content": script_content,
        },
    ]

    report = build_task_decomposition_report(
        "Criar recursos de madeira coletáveis",
        [],
        actions,
    )

    gathering = next(item for item in report["domains"] if item["domain"] == "gathering")
    assert gathering["status"] == "partial"
    assert report["status"] == "review_required"


@pytest.mark.parametrize(
    "instruction, actions, fake_source",
    [
        (
            "Adicionar inventário ao jogador",
            [{"type": "create_lua_script", "entity_id": "Player"}],
            "-- entity.add_item(playerId, 'wood', 2)\\nlocal docs = \"entity.add_item(playerId, 'wood', 2)\"",
        ),
        (
            "Criar sistema de crafting",
            [{"type": "create_lua_script", "entity_id": "Player"}],
            "-- entity.remove_item(playerId, 'wood', 2)\\n-- entity.add_item(playerId, 'plank', 1)",
        ),
        (
            "Implementar combate e dano",
            [
                {"type": "set_health", "entity_id": "Enemy"},
                {"type": "create_lua_script", "entity_id": "Enemy"},
            ],
            "-- entity.damage_entity(targetId, 10)",
        ),
    ],
)
def test_all_lua_capability_evidence_ignores_comments_and_strings(instruction, actions, fake_source):
    actions[-1]["script_content"] = fake_source
    report = build_task_decomposition_report(instruction, [], actions)

    requested = [item for item in report["domains"] if item["domain"] in {"inventory", "crafting", "combat"}]
    assert len(requested) == 1
    assert requested[0]["status"] == "partial"
    assert report["status"] == "review_required"
