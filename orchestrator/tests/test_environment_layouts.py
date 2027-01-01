import math

from app.environments import build_environment_prefabs


def test_forest_layout_is_seeded_and_preserves_a_clearing_and_trail():
    kwargs = {
        "environment_type": "forest",
        "name": "Forest",
        "position": [10.0, 2.0, -5.0],
        "radius": 24.0,
        "density": 16,
        "seed": 481516,
        "terrain_entity_id": "WorldTerrain",
    }

    first = build_environment_prefabs(**kwargs)
    second = build_environment_prefabs(**kwargs)

    assert first == second
    assert len(first) == kwargs["density"]
    assert len({item["name"] for item in first}) == len(first)
    for item in first:
        x, y, z = item["position"]
        dx, dz = x - 10.0, z + 5.0
        assert math.hypot(dx, dz) <= kwargs["radius"]
        assert y == 2.0
        assert item["terrain_entity_id"] == "WorldTerrain"
        assert math.hypot(dx, dz) >= kwargs["radius"] * 0.16
        assert abs(dz - 0.12 * dx) >= max(1.0, kwargs["radius"] * 0.055)


def test_natural_layout_changes_with_seed_without_leaving_area_bounds():
    base = {
        "environment_type": "rocky",
        "name": "Rocks",
        "position": [0.0, 0.0, 0.0],
        "radius": 18.0,
        "density": 12,
    }
    first = build_environment_prefabs(**base, seed=10)
    second = build_environment_prefabs(**base, seed=11)

    assert first != second
    for item in first + second:
        x, _, z = item["position"]
        assert math.hypot(x, z) <= base["radius"]


def test_dense_small_natural_layout_still_returns_requested_count():
    items = build_environment_prefabs(
        "forest", "Dense", [0.0, 0.0, 0.0], radius=5.0, density=30, seed=7
    )

    assert len(items) == 30
    assert len({item["name"] for item in items}) == 30
    assert all(math.hypot(item["position"][0], item["position"][2]) <= 5.0 for item in items)


def test_dense_natural_layout_never_places_props_in_reserved_areas():
    for seed in range(20):
        radius = 5.0
        items = build_environment_prefabs(
            "forest", "Dense", [3.0, 0.0, -2.0],
            radius=radius, density=30, seed=seed,
        )
        for item in items:
            x, _, z = item["position"]
            dx, dz = x - 3.0, z + 2.0
            assert math.hypot(dx, dz) >= radius * 0.16
            assert abs(dz - 0.12 * dx) >= max(1.0, radius * 0.055)


def test_camp_and_ruins_keep_their_existing_layout_contracts():
    camp = build_environment_prefabs("camp", "Camp", [0.0, 0.0, 0.0], density=5, seed=3)
    ruins = build_environment_prefabs("ruins", "Ruins", [0.0, 0.0, 0.0], density=5, seed=3)

    assert [item["prefab_type"] for item in camp] == [
        "campfire", "crate", "barrel", "fence", "crate"
    ]
    assert [item["prefab_type"] for item in ruins] == [
        "wall", "wall", "rock", "crate", "watchtower"
    ]
    assert math.isclose(math.hypot(*camp[0]["position"][::2]), 1.5, rel_tol=1e-6, abs_tol=1e-6)
