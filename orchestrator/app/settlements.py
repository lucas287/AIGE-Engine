"""Deterministic compact settlement layouts for AI Creator."""
import math
import random


_LAYOUTS = {
    "hamlet": [
        ("HouseWest", "house", (-5.0, 0.0, 0.0), 1.0),
        ("HouseEast", "house", (5.0, 0.0, 0.0), 0.9),
        ("MainFence", "fence", (0.0, 0.0, 7.0), 1.0),
        ("MainRoad", "path", (0.0, 0.0, 3.5), 1.0),
    ],
    "outpost": [
        ("MainHouse", "house", (0.0, 0.0, 0.0), 1.0),
        ("Watchtower", "watchtower", (7.0, 0.0, 5.0), 1.0),
        ("DefensiveWall", "wall", (0.0, 0.0, 7.0), 1.0),
        ("AccessRoad", "path", (3.5, 0.0, 2.5), 1.0),
    ],
}


def build_settlement_prefabs(
    settlement_type: str,
    name: str,
    position: list[float],
    seed: int = 1337,
    terrain_entity_id: str | None = None,
) -> list[dict]:
    """Expand a compact settlement into bounded, ordinary prefab actions."""
    if settlement_type not in _LAYOUTS:
        raise ValueError("Unsupported settlement type")
    if not isinstance(name, str) or not name or len(name) > 32:
        raise ValueError("Settlement name must contain 1 to 32 characters")
    if (not isinstance(position, (list, tuple)) or len(position) != 3
            or any(not isinstance(value, (int, float)) or not math.isfinite(value)
                   or abs(value) > 100000 for value in position)):
        raise ValueError("Settlement position must contain 3 bounded finite numbers")
    if not isinstance(seed, int) or isinstance(seed, bool) or not 0 <= seed <= 4294967295:
        raise ValueError("Settlement seed must be a non-negative 32-bit integer")

    rng = random.Random(seed)
    origin = [float(value) for value in position]
    result = []
    for part_name, prefab_type, offset, base_scale in _LAYOUTS[settlement_type]:
        jitter_x = rng.uniform(-0.35, 0.35)
        jitter_z = rng.uniform(-0.35, 0.35)
        factor = round(base_scale * rng.uniform(0.96, 1.04), 6)
        result.append({
            "type": "create_prefab",
            "name": f"{name}_{part_name}",
            "prefab_type": prefab_type,
            "position": [
                round(origin[0] + offset[0] + jitter_x, 6),
                origin[1],
                round(origin[2] + offset[2] + jitter_z, 6),
            ],
            "scale": [factor, factor, factor],
            **({"rotation": [0.0, -35.5, 0.0]} if part_name == "AccessRoad" else {}),
            **({"terrain_entity_id": terrain_entity_id} if terrain_entity_id else {}),
        })
    return result
