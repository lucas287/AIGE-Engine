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
