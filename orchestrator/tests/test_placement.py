import pytest

from app.placement import solve_construction_placement


def test_keeps_requested_position_when_already_valid():
    result = solve_construction_placement([2, 1, 3], [0.5, 0.5])
    assert result["status"] == "placed"
    assert result["position"] == [2.0, 1.0, 3.0]
    assert result["candidate_index"] == 0


def test_moves_to_first_deterministic_free_candidate():
    blocker = {"position": [0, 0, 0], "half_extents": [0.6, 1, 0.6]}
    result = solve_construction_placement(
        [0, 0, 0], [0.5, 0.5], [blocker],
        search_radius=2, grid_step=1, clearance=0,
    )
    assert result["status"] == "placed"
    assert result["position"] == [0.0, 0.0, -2.0]
    assert result["candidate_index"] == 9


def test_all_blocked_returns_stable_failure():
    blocker = {"position": [0, 0, 0], "half_extents": [10, 2, 10]}
    result = solve_construction_placement(
        [0, 0, 0], [0.5, 0.5], [blocker],
        search_radius=1, grid_step=1, candidate_budget=20,
    )
    assert result["status"] == "no_valid_position"
    assert result["failure_code"] == "static_collider_blocked"


def test_vertical_separation_and_dynamic_bodies_do_not_block():
    colliders = [
        {"position": [0, 5, 0], "half_extents": [2, 1, 2], "is_static": True},
        {"position": [0, 0, 0], "half_extents": [2, 2, 2], "is_static": False},
    ]
    result = solve_construction_placement([0, 0, 0], [0.5, 0.5], colliders)
    assert result["position"] == [0.0, 0.0, 0.0]


def test_terrain_validator_rejects_candidates_and_search_continues():
    def terrain(candidate, footprint):
        return "terrain_slope_exceeded" if candidate[0] == 0 else True

    result = solve_construction_placement(
        [0, 0, 0], [0.5, 0.5], search_radius=1, grid_step=1,
        terrain_validator=terrain,
    )
    assert result["status"] == "placed"
    assert result["position"] == [1.0, 0.0, 0.0]
    assert result["failure_counts"]["terrain_slope_exceeded"] == 2


def test_candidate_budget_is_enforced():
    blocker = {"position": [0, 0, 0], "half_extents": [10, 2, 10]}
    result = solve_construction_placement(
        [0, 0, 0], [0.5, 0.5], [blocker],
        search_radius=5, grid_step=1, candidate_budget=2,
    )
    assert result["status"] == "no_valid_position"
    assert result["failure_code"] == "candidate_budget_exhausted"
    assert result["candidates_checked"] == 2


@pytest.mark.parametrize(
    "kwargs",
    [
        {"requested_position": [float("nan"), 0, 0]},
        {"requested_position": [0, 0], "footprint_half_extents": [1, 1]},
    ],
)
def test_rejects_invalid_vectors(kwargs):
    defaults = {"requested_position": [0, 0, 0], "footprint_half_extents": [1, 1]}
    defaults.update(kwargs)
    with pytest.raises(ValueError):
        solve_construction_placement(**defaults)


def test_rejects_invalid_search_limits():
    with pytest.raises(ValueError):
        solve_construction_placement([0, 0, 0], [1, 1], grid_step=0)
    with pytest.raises(ValueError):
        solve_construction_placement([0, 0, 0], [1, 1], candidate_budget=0)


def test_clearance_margin_blocks_touching_positions():
    blocker = {"position": [0, 0, 0], "half_extents": [0.5, 1, 0.5]}
    result = solve_construction_placement(
        [1.0, 0, 0], [0.5, 0.5], [blocker],
        clearance=0.1, search_radius=2, grid_step=1,
    )
    assert result["status"] == "placed"
    assert result["position"] != [1.0, 0.0, 0.0]


def test_identical_inputs_produce_identical_results():
    blocker = {"position": [0, 0, 0], "half_extents": [0.6, 1, 0.6]}
    first = solve_construction_placement([0, 0, 0], [0.5, 0.5], [blocker], search_radius=2)
    second = solve_construction_placement([0, 0, 0], [0.5, 0.5], [blocker], search_radius=2)
    assert first == second



def test_search_rejects_terrain_edge_and_finds_nearest_valid_footprint():
    def terrain(candidate, footprint):
        if abs(candidate[0]) + footprint[0] > 1.0 or abs(candidate[2]) + footprint[1] > 1.0:
            return "terrain_footprint_out_of_bounds"
        return True

    result = solve_construction_placement(
        [0.75, 0.0, 0.0], [0.5, 0.5],
        search_radius=1.0, grid_step=0.5, candidate_budget=32,
        terrain_validator=terrain,
    )

    assert result["status"] == "placed"
    x, _, z = result["position"]
    assert abs(x) + 0.5 <= 1.0
    assert abs(z) + 0.5 <= 1.0
    assert result["failure_counts"]["terrain_footprint_out_of_bounds"] > 0
