"""Deterministic, bounded high-level environment layouts for AI Creator."""
import math
import random


_ENVIRONMENT_TYPES = {"forest", "rocky", "camp", "ruins"}


def _sample_natural_position(
    rng: random.Random,
    origin: list[float],
    radius: float,
    density: int,
    placed: list[tuple[float, float]],
) -> tuple[float, float]:
    """Place natural props with spacing while preserving a clearing and a winding trail."""
    clearing_radius = radius * 0.16
    trail_half_width = max(1.0, radius * 0.055)
    minimum_spacing = max(1.0, radius / math.sqrt(max(1, density)) * 0.45)

    def candidate() -> tuple[float, float]:
        angle = rng.uniform(0.0, 2.0 * math.pi)
        distance = radius * math.sqrt(rng.random())
        return (
            origin[0] + math.cos(angle) * distance,
            origin[2] + math.sin(angle) * distance,
        )

    def reserved(x: float, z: float) -> bool:
        dx, dz = x - origin[0], z - origin[2]
        # Keep the center readable as a player-sized clearing.
        if dx * dx + dz * dz < clearing_radius * clearing_radius:
            return True
        # A gently bending, continuous corridor remains open through the area.
        trail_center_z = origin[2] + 0.12 * dx
        return abs(z - trail_center_z) < trail_half_width

    best: tuple[float, float] | None = None
    best_spacing = -1.0
    for _ in range(120):
        x, z = candidate()
        if reserved(x, z):
            continue
        nearest = min(
            (math.hypot(x - px, z - pz) for px, pz in placed),
            default=minimum_spacing,
        )
        if nearest >= minimum_spacing:
            return x, z
        if nearest > best_spacing:
            best, best_spacing = (x, z), nearest

    # Dense, small areas still receive the requested number of props. If the
    # spacing target cannot be met, choose the best non-reserved candidate.
    if best is not None:
        return best

    # If random sampling misses every valid point, use a deterministic grid
    # fallback. Never sacrifice the clearing or trail to satisfy the count.
    grid_best: tuple[float, float] | None = None
    grid_best_spacing = -1.0
    grid_step = radius / 20.0
    for grid_x in range(-20, 21):
        for grid_z in range(-20, 21):
            dx, dz = grid_x * grid_step, grid_z * grid_step
            if dx * dx + dz * dz > radius * radius:
                continue
            x, z = origin[0] + dx, origin[2] + dz
            if reserved(x, z):
                continue
            nearest = min(
                (math.hypot(x - px, z - pz) for px, pz in placed),
                default=minimum_spacing,
            )
            if nearest > grid_best_spacing:
                grid_best, grid_best_spacing = (x, z), nearest

    if grid_best is None:
        raise RuntimeError("Unable to place environment prop without blocking reserved areas")
    return grid_best


def build_environment_prefabs(
    environment_type: str,
    name: str,
    position: list[float],
    radius: float = 20.0,
    density: int = 12,
    seed: int = 1337,
    terrain_entity_id: str | None = None,
) -> list[dict]:
    """Expand one environment request into ordinary allowlisted prefabs."""
    if environment_type not in _ENVIRONMENT_TYPES:
        raise ValueError("Unsupported environment type")
    if not isinstance(name, str) or not name or len(name) > 32:
        raise ValueError("Environment name must contain 1 to 32 characters")
    if (not isinstance(position, (list, tuple)) or len(position) != 3
            or any(not isinstance(value, (int, float)) or not math.isfinite(value)
                   or abs(value) > 100000 for value in position)):
        raise ValueError("Environment position must contain 3 bounded finite numbers")
    if not isinstance(radius, (int, float)) or not math.isfinite(radius) or not 5.0 <= radius <= 100.0:
        raise ValueError("Environment radius must be between 5 and 100")
    if not isinstance(density, int) or isinstance(density, bool) or not 1 <= density <= 30:
        raise ValueError("Environment density must be between 1 and 30")
    if not isinstance(seed, int) or isinstance(seed, bool) or not 0 <= seed <= 4294967295:
        raise ValueError("Environment seed must be a non-negative 32-bit integer")

    rng = random.Random(seed)
    origin = [float(value) for value in position]
    layouts = {
        "forest": ["tree", "pine_tree", "tree", "bush", "rock"],
        "rocky": ["rock", "rock", "rock", "pine_tree", "bush"],
        "camp": ["campfire", "crate", "barrel", "fence", "crate"],
        "ruins": ["wall", "wall", "rock", "crate", "watchtower"],
    }
    objects = []
    placed: list[tuple[float, float]] = []
    for index in range(density):
        prefab = layouts[environment_type][index % len(layouts[environment_type])]
        if environment_type == "camp":
            # Keep the campfire near the center; distribute supplies around it.
            angle = (2.0 * math.pi * index / max(1, density)) + rng.uniform(-0.12, 0.12)
            distance = 1.5 if prefab == "campfire" else radius * (0.28 + 0.22 * rng.random())
            x = origin[0] + math.cos(angle) * distance
            z = origin[2] + math.sin(angle) * distance
        elif environment_type == "ruins":
            angle = (2.0 * math.pi * index / max(1, density)) + rng.uniform(-0.08, 0.08)
            distance = radius * (0.35 + 0.25 * rng.random())
            x = origin[0] + math.cos(angle) * distance
            z = origin[2] + math.sin(angle) * distance
        elif environment_type in {"forest", "rocky"}:
            x, z = _sample_natural_position(rng, origin, float(radius), density, placed)
        else:
            angle = rng.uniform(0.0, 2.0 * math.pi)
            distance = radius * math.sqrt(rng.random())
            x = origin[0] + math.cos(angle) * distance
            z = origin[2] + math.sin(angle) * distance

        placed.append((x, z))
        scale_factor = round(rng.uniform(0.8, 1.25), 6)
        objects.append({
            "type": "create_prefab",
            "name": f"{name}_{index + 1:02d}",
            "prefab_type": prefab,
            "position": [round(x, 6), origin[1], round(z, 6)],
            "scale": [scale_factor, scale_factor, scale_factor],
            **({"terrain_entity_id": terrain_entity_id} if terrain_entity_id else {}),
        })
    return objects
