"""Deterministic, bounded high-level environment layouts for AI Creator."""
import math
import random


_ENVIRONMENT_TYPES = {"forest", "rocky", "camp", "ruins"}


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
    for index in range(density):
        prefab = layouts[environment_type][index % len(layouts[environment_type])]
        if environment_type == "camp":
            # Keep the campfire near the center; distribute supplies around it.
            angle = (2.0 * math.pi * index / max(1, density)) + rng.uniform(-0.12, 0.12)
            distance = 1.5 if prefab == "campfire" else radius * (0.28 + 0.22 * rng.random())
        elif environment_type == "ruins":
            angle = (2.0 * math.pi * index / max(1, density)) + rng.uniform(-0.08, 0.08)
            distance = radius * (0.35 + 0.25 * rng.random())
        else:
            angle = rng.uniform(0.0, 2.0 * math.pi)
            distance = radius * math.sqrt(rng.random())
        x = round(origin[0] + math.cos(angle) * distance, 6)
        z = round(origin[2] + math.sin(angle) * distance, 6)
        scale_factor = round(rng.uniform(0.8, 1.25), 6)
        objects.append({
            "type": "create_prefab",
            "name": f"{name}_{index + 1:02d}",
            "prefab_type": prefab,
            "position": [x, origin[1], z],
            "scale": [scale_factor, scale_factor, scale_factor],
            **({"terrain_entity_id": terrain_entity_id} if terrain_entity_id else {}),
        })
    return objects
