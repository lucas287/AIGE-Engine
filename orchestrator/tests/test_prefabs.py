from app.prefabs import build_prefab_parts

import pytest


@pytest.mark.parametrize(
    ("prefab_type", "expected_parts"),
    [
        ("tent", {"Floor", "Canvas", "EntranceFlap", "RidgePole"}),
        ("well", {"StoneBase", "Water", "PostLeft", "PostRight", "CrossBeam", "Roof"}),
        ("forge", {"StoneBase", "Hearth", "Chimney", "AnvilBase", "AnvilTop", "CoalGlow"}),
        ("gate", {"PostLeft", "PostRight", "Header", "GateLeaf", "Brace"}),
        ("wooden_cart", {"Bed", "SideLeft", "SideRight", "Front", "Back", "Axle", "WheelLeft", "WheelRight"}),
    ],
)
def test_survival_prefabs_expand_into_named_editable_parts(prefab_type, expected_parts):
    parts = build_prefab_parts(prefab_type)

    assert {part["name"] for part in parts} == expected_parts
    assert all(part["primitive"] in {"cube", "plane", "sphere", "cylinder", "cone"} for part in parts)
    assert all(len(part["position"]) == 3 and len(part["scale"]) == 3 for part in parts)
    assert all(all(value > 0 for value in part["scale"]) for part in parts)
    assert all(len(part["base_color"]) == 3 for part in parts)


def test_survival_prefabs_apply_non_uniform_scale_to_positions_and_dimensions():
    parts = build_prefab_parts("tent", [2.0, 1.5, 0.5])
    floor = next(part for part in parts if part["name"] == "Floor")
    assert floor["position"] == [0.0, 0.12, 0.0]
    assert floor["scale"] == [6.4, 0.24, 2.1]

    cart = build_prefab_parts("wooden_cart")
    axle = next(part for part in cart if part["name"] == "Axle")
    wheel = next(part for part in cart if part["name"] == "WheelLeft")
    assert axle["rotation"] == [1.5708, 0, 0]
    assert wheel["rotation"] == [1.5708, 0, 0]


@pytest.mark.parametrize(
    "invalid_scale",
    [
        [1.0, 1.0],
        [0.0, 1.0, 1.0],
        [51.0, 1.0, 1.0],
        [True, 1.0, 1.0],
        ["2", 1.0, 1.0],
        [float("nan"), 1.0, 1.0],
        [None, 1.0, 1.0],
        "123",
        None,
    ],
)
def test_prefab_scale_rejects_invalid_dimensions(invalid_scale):
    with pytest.raises(ValueError):
        build_prefab_parts("tent", invalid_scale)


def test_unknown_prefab_type_is_rejected():
    with pytest.raises(ValueError, match="Unsupported prefab type"):
        build_prefab_parts("dragon")
