"""Deterministic, bounded search for collision-free construction positions."""
from __future__ import annotations

import math
from collections.abc import Callable, Iterable, Mapping, Sequence
from typing import Any


def _finite_vector(value: Sequence[float], size: int, label: str) -> tuple[float, ...]:
    if len(value) != size:
        raise ValueError(f"{label} must contain {size} numbers")
    result = tuple(float(component) for component in value)
    if not all(math.isfinite(component) for component in result):
        raise ValueError(f"{label} must contain only finite numbers")
    return result


def _ring_offsets(ring: int) -> Iterable[tuple[int, int]]:
    """Yield a square ring clockwise, beginning at its north-west corner."""
    for x in range(-ring, ring + 1):
        yield x, -ring
    for z in range(-ring + 1, ring + 1):
        yield ring, z
    for x in range(ring - 1, -ring - 1, -1):
        yield x, ring
    for z in range(ring - 1, -ring, -1):
        yield -ring, z


def _overlaps_static(
    position: tuple[float, float, float],
    half_extents: tuple[float, float, float],
    colliders: Iterable[Mapping[str, Any]],
    clearance: float,
) -> bool:
    for collider in colliders:
        if collider.get("is_static", True) is not True:
            continue
        other_position = _finite_vector(collider["position"], 3, "collider position")
        other_extents = _finite_vector(collider["half_extents"], 3, "collider half_extents")
        if any(value < 0.0 for value in other_extents):
            raise ValueError("collider half_extents cannot be negative")
        if all(
            abs(position[axis] - other_position[axis])
            < half_extents[axis] + other_extents[axis] + clearance
            for axis in range(3)
        ):
            return True
    return False


def _candidate_offsets(search_radius: float, grid_step: float) -> Iterable[tuple[int, int]]:
    """Lazily yield in-radius grid offsets in a stable clockwise order."""
    yield 0, 0
    max_ring = int(math.floor(search_radius / grid_step))
    for ring in range(1, max_ring + 1):
        for grid_x, grid_z in _ring_offsets(ring):
            if math.hypot(grid_x * grid_step, grid_z * grid_step) <= search_radius + 1e-9:
                yield grid_x, grid_z


def solve_construction_placement(
    requested_position: Sequence[float],
    footprint_half_extents: Sequence[float],
    colliders: Iterable[Mapping[str, Any]] = (),
    *,
    half_height: float = 0.5,
    clearance: float = 0.1,
    search_radius: float = 4.0,
    grid_step: float = 1.0,
    candidate_budget: int = 128,
    terrain_validator: Callable[[tuple[float, float, float], tuple[float, float]], bool | str] | None = None,
) -> dict[str, Any]:
    """Find the first deterministic valid position without changing the requested point.

    The terrain callback returns True for a valid footprint or a stable failure code.
    Collider checks use axis-aligned boxes and include vertical separation.
    """
    requested = _finite_vector(requested_position, 3, "requested_position")
    footprint = _finite_vector(footprint_half_extents, 2, "footprint_half_extents")
    scalars = (half_height, clearance, search_radius, grid_step)
    if not all(math.isfinite(float(value)) for value in scalars):
        raise ValueError("placement dimensions and search settings must be finite")
    if any(value < 0.0 for value in footprint) or half_height < 0.0 or clearance < 0.0:
        raise ValueError("footprint, half_height, and clearance cannot be negative")
    if search_radius < 0.0 or grid_step <= 0.0:
        raise ValueError("search_radius must be non-negative and grid_step must be positive")
    if not isinstance(candidate_budget, int) or isinstance(candidate_budget, bool) or candidate_budget < 1:
        raise ValueError("candidate_budget must be a positive integer")

    collider_list = tuple(colliders)
    checked = 0
    failure_counts: dict[str, int] = {}
    budget_exhausted = False
    for grid_x, grid_z in _candidate_offsets(search_radius, grid_step):
        if checked >= candidate_budget:
            budget_exhausted = True
            break
        dx, dz = grid_x * grid_step, grid_z * grid_step
        candidate = (requested[0] + dx, requested[1], requested[2] + dz)
        checked += 1

        terrain_result = terrain_validator(candidate, footprint) if terrain_validator else True
        if terrain_result is not True:
            code = terrain_result if isinstance(terrain_result, str) else "terrain_invalid"
            failure_counts[code] = failure_counts.get(code, 0) + 1
            continue

        candidate_extents = (footprint[0], half_height, footprint[1])
        if _overlaps_static(candidate, candidate_extents, collider_list, clearance):
            failure_counts["static_collider_blocked"] = failure_counts.get("static_collider_blocked", 0) + 1
            continue

        return {
            "status": "placed",
            "position": [round(value, 6) for value in candidate],
            "offset": [round(dx, 6), round(dz, 6)],
            "candidate_index": checked - 1,
            "candidates_checked": checked,
            "failure_counts": failure_counts,
        }

    failure_code = "candidate_budget_exhausted" if budget_exhausted else (
        max(failure_counts, key=failure_counts.get) if failure_counts else "search_radius_exhausted"
    )
    return {
        "status": "no_valid_position",
        "failure_code": failure_code,
        "candidates_checked": checked,
        "failure_counts": failure_counts,
    }
