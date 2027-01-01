from datetime import datetime, timezone
from pathlib import Path
import json
import math
import hashlib
import difflib
import os
import re
import shutil
import subprocess
from uuid import uuid4

from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field
from typing import Literal

from .providers import ProviderError, diagnose_project_context, diagnose_test_result, generate_actions
from .repairs import router as repairs_router
from .scene_repairs import router as scene_repairs_router
from .placement import solve_construction_placement
from .prefabs import build_prefab_parts
from .environments import build_environment_prefabs
from .settlements import build_settlement_prefabs
from .capabilities import capability_catalog, build_task_decomposition_report
from .plan_completion import (MAX_COMPLETION_ROUNDS, build_completion_context,
                              build_completion_instruction, completion_candidates,
                              merge_completion_actions)

app = FastAPI(title="AIGE Orchestrator", version="0.3.0")
BASE = Path(__file__).resolve().parents[2]
WORKSPACE = Path(os.getenv("AIGE_WORKSPACE", str(BASE / "projects"))).resolve()
TEST_BUILD_DIR = Path(os.getenv("AIGE_ENGINE_BUILD_DIR", str(BASE / "engine" / "build"))).resolve()
TEST_TIMEOUT_SECONDS = 180
BUILD_TIMEOUT_SECONDS = 600
TASKS = BASE / "tasks"
AUDIT = BASE / "audit.jsonl"
WORKSPACE.mkdir(parents=True, exist_ok=True)
TASKS.mkdir(parents=True, exist_ok=True)

IGNORED_DIRS = {".git", "build", "node_modules", ".venv", "__pycache__"}
ALLOWED_CONTEXT_SUFFIXES = {".aige", ".scene", ".lua", ".obj", ".mtl", ".png", ".jpg", ".jpeg", ".cpp", ".hpp", ".h", ".json", ".md", ".txt"}

class CompositePart(BaseModel):
    name: str = Field(min_length=1, max_length=48, pattern=r"^[A-Za-z0-9_-]+$")
    primitive: Literal["cube", "plane", "sphere", "cylinder", "cone"]
    position: list[float] = Field(default_factory=lambda: [0.0, 0.0, 0.0])
    rotation: list[float] = Field(default_factory=lambda: [0.0, 0.0, 0.0])
    scale: list[float] = Field(default_factory=lambda: [1.0, 1.0, 1.0])
    base_color: list[float] = Field(default_factory=lambda: [0.7, 0.7, 0.7])
    roughness: float = 0.7
    metallic: float = 0.0
    collision: bool = False
    model_config = {"extra": "forbid"}


class PlannedAction(BaseModel):
    type: Literal["create_scene", "create_entity", "create_primitive", "create_composite", "create_prefab", "create_environment", "create_settlement", "create_terrain", "set_transform", "set_material", "set_mesh", "set_physics", "set_camera", "set_directional_light", "set_interactable", "set_health", "attach_lua_script", "create_lua_script", "update_lua_script"]
    name: str | None = Field(default=None, min_length=1, max_length=80)
    parts: list[CompositePart] | None = Field(default=None, max_length=20)
    prefab_type: Literal["tree", "pine_tree", "rock", "bush", "crate", "barrel", "fence", "campfire", "house", "watchtower", "bridge", "wall", "path", "tent", "well", "forge", "gate", "wooden_cart"] | None = None
    environment_type: Literal["forest", "rocky", "camp", "ruins"] | None = None
    environment_radius: float | None = Field(default=None, ge=5.0, le=100.0)
    environment_density: int | None = Field(default=None, ge=1, le=30)
    environment_seed: int | None = Field(default=None, ge=0, le=4294967295)
    settlement_type: Literal["hamlet", "outpost"] | None = None
    settlement_seed: int | None = Field(default=None, ge=0, le=4294967295)
    entity_id: str | None = Field(default=None, min_length=1, max_length=80)
    position: list[float] | None = None
    terrain_entity_id: str | None = Field(default=None, min_length=1, max_length=80)
    terrain_footprint_half_extents: list[float] | None = Field(default=None, min_length=2, max_length=2)
    terrain_max_slope_degrees: float | None = Field(default=None, ge=0.0, le=89.0)
    terrain_max_height_variation: float | None = Field(default=None, ge=0.0, le=1000.0)
    auto_place: bool | None = None
    placement_footprint_half_extents: list[float] | None = Field(default=None, min_length=2, max_length=2)
    placement_half_height: float | None = Field(default=None, ge=0.0, le=1000.0)
    placement_search_radius: float | None = Field(default=None, ge=0.0, le=100.0)
    placement_grid_step: float | None = Field(default=None, gt=0.0, le=100.0)
    placement_clearance: float | None = Field(default=None, ge=0.0, le=10.0)
    placement_candidate_budget: int | None = Field(default=None, ge=1, le=5000)
    rotation: list[float] | None = None
    scale: list[float] | None = None
    base_color: list[float] | None = None
    roughness: float | None = None
    metallic: float | None = None
    script_path: str | None = Field(default=None, max_length=240)
    asset_path: str | None = Field(default=None, max_length=240)
    primitive: Literal["cube", "plane", "sphere", "cylinder", "cone"] | None = None
    script_content: str | None = Field(default=None, max_length=16384)
    fov_degrees: float | None = None
    near_plane: float | None = None
    far_plane: float | None = None
    primary: bool | None = None
    light_color: list[float] | None = None
    intensity: float | None = None
    interactable_enabled: bool | None = None
    interaction_prompt: str | None = Field(default=None, max_length=127)
    interaction_max_distance: float | None = None
    health_current: float | None = Field(default=None, ge=0.0, le=1000000.0)
    health_maximum: float | None = Field(default=None, gt=0.0, le=1000000.0)
    half_extents: list[float] | None = None
    mass: float | None = None
    restitution: float | None = None
    use_gravity: bool | None = None
    is_static: bool | None = None
    terrain_width: int | None = Field(default=None, ge=2, le=1025)
    terrain_depth: int | None = Field(default=None, ge=2, le=1025)
    terrain_cell_size: float | None = None
    terrain_seed: int | None = Field(default=None, ge=0, le=4294967295)
    terrain_amplitude: float | None = None
    terrain_frequency: float | None = None
    terrain_octaves: int | None = Field(default=None, ge=1, le=8)
    model_config = {"extra": "forbid"}

def validate_plan_reference_order(actions: list[PlannedAction]) -> None:
    """Reject references to entities/terrain that are created later in the same plan.

    References not declared by this plan are left to the native editor, which
    validates them against the currently open scene and component types.
    """
    creators: dict[str, tuple[int, str, str]] = {}

    def register_creator(name: object, index: int, creator_type: str) -> None:
        if not isinstance(name, str) or not name.strip():
            return
        key = name.casefold()
        if key in creators:
            raise ValueError(f"Plan contains duplicate entity name: {name}")
        creators[key] = (index, creator_type, name)

    for index, action in enumerate(actions):
        if action.type in {"create_entity", "create_terrain"}:
            register_creator(action.name, index, action.type)
        elif action.type == "create_composite":
            for part in action.parts or []:
                part_name = part.name if hasattr(part, "name") else (
                    part.get("name") if isinstance(part, dict) else None
                )
                if isinstance(action.name, str) and isinstance(part_name, str):
                    register_creator(f"{action.name}_{part_name}", index, "create_composite_part")

    for index, action in enumerate(actions):
        target = action.entity_id
        target_creator = creators.get(target.casefold()) if isinstance(target, str) else None
        if target_creator is not None:
            creator_index, _, _ = target_creator
            if creator_index >= index:
                raise ValueError(
                    f"Action {index} ({action.type}) references entity '{target}' "
                    "before it is created"
                )

        terrain_target = action.terrain_entity_id
        terrain_creator = (
            creators.get(terrain_target.casefold())
            if isinstance(terrain_target, str) else None
        )
        if terrain_creator is not None:
            creator_index, creator_type, _ = terrain_creator
            if creator_type != "create_terrain":
                raise ValueError(
                    f"Action {index} ({action.type}) references '{terrain_target}' "
                    "as terrain, but the plan creates it as a regular entity or composite part"
                )
            if creator_index >= index:
                raise ValueError(
                    f"Action {index} ({action.type}) references terrain '{terrain_target}' "
                    "before it is created"
                )


def validate_lua_script_update(root: Path, action: PlannedAction, item: dict) -> None:
    if not action.entity_id or not action.script_path or not action.script_content:
        raise ValueError("update_lua_script requires entity_id, script_path, and script_content")
    relative = Path(action.script_path)
    if (
        relative.is_absolute()
        or ".." in relative.parts or "." in relative.parts
        or "\\" in action.script_path or ":" in action.script_path
        or relative.suffix.lower() != ".lua"
        or not relative.parts or relative.parts[0].casefold() != "scripts"
    ):
        raise ValueError("Updated Lua script path must be a safe relative path inside Assets/Scripts")
    if (
        chr(0) in action.script_content
        or not action.script_content.strip()
        or len(action.script_content.encode("utf-8")) > 16384
    ):
        raise ValueError("Updated Lua source must be non-empty text up to 16 KB")

    assets_root = (root / "Assets").resolve()
    if root.resolve() not in assets_root.parents:
        raise ValueError("Assets directory escapes the project")
    candidate = assets_root.joinpath(*relative.parts)
    cursor = assets_root
    for part in relative.parts:
        cursor = cursor / part
        if cursor.is_symlink():
            raise ValueError("Updated Lua script path cannot contain symlinks")
    if not candidate.is_file():
        raise ValueError("Updated Lua script must already exist inside Assets/Scripts")
    resolved = candidate.resolve(strict=True)
    if assets_root not in resolved.parents:
        raise ValueError("Updated Lua script resolves outside Assets")
    raw = resolved.read_bytes()
    if len(raw) > 16384:
        raise ValueError("Existing Lua script exceeds the 16 KB update limit")
    try:
        old_content = raw.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise ValueError("Existing Lua script must be UTF-8 text") from exc

    item["script_before_sha256"] = hashlib.sha256(raw).hexdigest()
    item["script_diff"] = "".join(difflib.unified_diff(
        old_content.splitlines(keepends=True),
        action.script_content.splitlines(keepends=True),
        fromfile=f"a/Assets/{action.script_path}",
        tofile=f"b/Assets/{action.script_path}",
    ))[:32768]


def generate_primitive_obj(primitive: str) -> str:
    """Return a small deterministic OBJ mesh for an allowlisted primitive."""
    if primitive == "cube":
        vertices = [(-0.5,-0.5,-0.5),(0.5,-0.5,-0.5),(0.5,0.5,-0.5),(-0.5,0.5,-0.5),
                    (-0.5,-0.5,0.5),(0.5,-0.5,0.5),(0.5,0.5,0.5),(-0.5,0.5,0.5)]
        triangles = [(1,3,2),(1,4,3),(5,6,7),(5,7,8),(1,5,8),(1,8,4),
                     (2,3,7),(2,7,6),(1,2,6),(1,6,5),(4,8,7),(4,7,3)]
    elif primitive == "plane":
        vertices = [(-0.5,0.0,-0.5),(0.5,0.0,-0.5),(0.5,0.0,0.5),(-0.5,0.0,0.5)]
        triangles = [(1,3,2),(1,4,3)]
    elif primitive == "sphere":
        vertices = []
        triangles = []
        latitude_steps, longitude_steps = 8, 12
        for lat in range(latitude_steps + 1):
            theta = math.pi * lat / latitude_steps
            for lon in range(longitude_steps):
                phi = 2.0 * math.pi * lon / longitude_steps
                vertices.append((0.5 * math.sin(theta) * math.cos(phi),
                                 0.5 * math.cos(theta),
                                 0.5 * math.sin(theta) * math.sin(phi)))
        for lat in range(latitude_steps):
            for lon in range(longitude_steps):
                a = lat * longitude_steps + lon + 1
                b = lat * longitude_steps + ((lon + 1) % longitude_steps) + 1
                c = (lat + 1) * longitude_steps + ((lon + 1) % longitude_steps) + 1
                d = (lat + 1) * longitude_steps + lon + 1
                if lat > 0:
                    triangles.append((a, d, b))
                if lat < latitude_steps - 1:
                    triangles.append((b, d, c))
    elif primitive in {"cylinder", "cone"}:
        segments = 16
        vertices = []
        triangles = []
        for index in range(segments):
            angle = 2.0 * math.pi * index / segments
            vertices.append((0.5 * math.cos(angle), -0.5, 0.5 * math.sin(angle)))
        if primitive == "cylinder":
            for index in range(segments):
                angle = 2.0 * math.pi * index / segments
                vertices.append((0.5 * math.cos(angle), 0.5, 0.5 * math.sin(angle)))
            bottom_center = len(vertices) + 1
            vertices.append((0.0, -0.5, 0.0))
            top_center = len(vertices) + 1
            vertices.append((0.0, 0.5, 0.0))
            for index in range(segments):
                nxt = (index + 1) % segments
                bottom_a, bottom_b = index + 1, nxt + 1
                top_a, top_b = segments + index + 1, segments + nxt + 1
                triangles.extend([(bottom_a, top_a, top_b), (bottom_a, top_b, bottom_b),
                                  (bottom_center, bottom_b, bottom_a),
                                  (top_center, top_a, top_b)])
        else:
            apex = len(vertices) + 1
            vertices.append((0.0, 0.5, 0.0))
            center = len(vertices) + 1
            vertices.append((0.0, -0.5, 0.0))
            for index in range(segments):
                nxt = (index + 1) % segments
                a, b = index + 1, nxt + 1
                triangles.extend([(a, apex, b), (center, b, a)])
    else:
        raise ValueError("Unsupported primitive")
    lines = [f"o AIGE_{primitive}"]
    lines.extend(f"v {x:.6f} {y:.6f} {z:.6f}" for x, y, z in vertices)
    lines.extend(f"f {a} {b} {c}" for a, b, c in triangles)
    return "\n".join(lines) + "\n"


def find_composite_overlap_warnings(colliders: list[dict]) -> list[dict]:
    """Report substantial overlaps between generated static composite colliders.

    Bounds are conservative axis-aligned boxes derived from collider half-extents;
    rotations are intentionally not applied, so warnings are advisory only.
    """
    warnings = []
    for index, first in enumerate(colliders):
        for second in colliders[index + 1:]:
            overlaps = [
                min(first["position"][axis] + first["half_extents"][axis],
                    second["position"][axis] + second["half_extents"][axis])
                - max(first["position"][axis] - first["half_extents"][axis],
                      second["position"][axis] - second["half_extents"][axis])
                for axis in range(3)
            ]
            substantial = all(
                overlap > 0.25 * min(first["half_extents"][axis], second["half_extents"][axis])
                for axis, overlap in enumerate(overlaps)
            )
            if substantial:
                warnings.append({
                    "code": "composite_static_colliders_overlap",
                    "entities": [first["entity_id"], second["entity_id"]],
                    "overlap_depth": [round(value, 4) for value in overlaps],
                    "message": (
                        f"Static colliders for {first['entity_id']} and {second['entity_id']} "
                        "overlap substantially; check whether this is intentional."
                    ),
                    "approximation": "Axis-aligned bounds; rotation is not included.",
                })
    return warnings


def find_path_obstruction_warnings(path_parts: list[dict], colliders: list[dict]) -> list[dict]:
    """Warn when a generated path segment is materially blocked by another static collider.

    Path bounds come from visual composite-part scales. Ground/floor colliders are
    ignored because paths are expected to sit on the ground. Bounds are axis-aligned
    and advisory; rotations and curved geometry are not evaluated.
    """
    warnings = []
    ground_tokens = ("ground", "floor", "terrain")
    for path in path_parts:
        for collider in colliders:
            if collider["entity_id"] == path["entity_id"]:
                continue
            if any(token in collider["entity_id"].casefold() for token in ground_tokens):
                continue
            overlap = [
                min(path["position"][axis] + path["half_extents"][axis],
                    collider["position"][axis] + collider["half_extents"][axis])
                - max(path["position"][axis] - path["half_extents"][axis],
                      collider["position"][axis] - collider["half_extents"][axis])
                for axis in range(3)
            ]
            if all(depth > 0.02 for depth in overlap):
                warnings.append({
                    "code": "generated_path_obstructed",
                    "entities": [path["entity_id"], collider["entity_id"]],
                    "overlap_depth": [round(value, 4) for value in overlap],
                    "message": (
                        f"Generated path segment '{path['entity_id']}' intersects "
                        f"static obstacle '{collider['entity_id']}'; move the obstacle "
                        "or reroute the path to preserve player clearance."
                    ),
                    "approximation": "Axis-aligned visual path bounds and static collider bounds; rotations are not included.",
                })
    return warnings


def find_player_spawn_overlap_warnings(actions: list[dict]) -> list[dict]:
    """Warn when a gravity-driven player starts materially inside a static collider.

    This is a conservative axis-aligned check. It ignores rotation and is advisory:
    intentional spawn volumes or unusual collider layouts still need human review.
    """
    # API plans are Pydantic PlannedAction instances; unit tests may pass dictionaries.
    actions = [
        action.model_dump() if hasattr(action, "model_dump") else action
        for action in actions
    ]
    names = {
        action.get("name")
        for action in actions
        if action.get("type") == "create_entity" and isinstance(action.get("name"), str)
    }
    players = {
        name for name in names
        if any(token in name.casefold() for token in ("player", "character", "jogador"))
    }
    if not players:
        return []

    positions = {}
    physics = {}
    for action in actions:
        entity_id = action.get("entity_id")
        if not isinstance(entity_id, str):
            continue
        if action.get("type") == "set_transform" and isinstance(action.get("position"), list):
            positions[entity_id] = action["position"]
        elif action.get("type") == "set_physics":
            physics[entity_id] = action

    static_colliders = [
        (entity_id, positions.get(entity_id, [0.0, 0.0, 0.0]), body.get("half_extents"))
        for entity_id, body in physics.items()
        if body.get("is_static") is True
        and isinstance(body.get("half_extents"), list)
        and len(body["half_extents"]) == 3
    ]
    warnings = []
    for player in sorted(players):
        body = physics.get(player)
        half_extents = body.get("half_extents") if isinstance(body, dict) else None
        position = positions.get(player, [0.0, 0.0, 0.0])
        if (not isinstance(body, dict) or body.get("is_static") is not False
                or not isinstance(half_extents, list) or len(half_extents) != 3):
            continue
        for collider_id, collider_position, collider_extents in static_colliders:
            if collider_id == player:
                continue
            if (not isinstance(position, list) or len(position) != 3
                    or not isinstance(collider_position, list) or len(collider_position) != 3):
                continue
            overlap = [
                min(position[axis] + half_extents[axis],
                    collider_position[axis] + collider_extents[axis])
                - max(position[axis] - half_extents[axis],
                      collider_position[axis] - collider_extents[axis])
                for axis in range(3)
            ]
            if all(depth > 0.05 for depth in overlap):
                warnings.append({
                    "code": "player_spawn_inside_static_collider",
                    "entities": [player, collider_id],
                    "overlap_depth": [round(value, 4) for value in overlap],
                    "message": (
                        f"Player '{player}' starts inside static collider '{collider_id}'; "
                        "move the spawn point or the obstacle before testing gameplay."
                    ),
                    "approximation": "Axis-aligned collider bounds; rotation and intentional spawn volumes are not evaluated.",
                })
    return warnings



def build_construction_report(actions: list[dict], spatial_warnings: list[dict],
                              source_actions: list[dict] | None = None) -> dict:
    """Summarize expanded-plan checks and source-blueprint composition."""
    action_counts = {}
    for action in actions:
        action_type = action.get("type", "unknown")
        action_counts[action_type] = action_counts.get(action_type, 0) + 1

    warning_codes = [item.get("code", "unknown") for item in spatial_warnings]
    composition_actions = source_actions if source_actions is not None else actions
    checks = [
        {"code": "editor_action_budget", "status": "passed",
         "message": f"{len(actions)} editor actions; the validated limit is 100."},
        {"code": "entity_name_uniqueness", "status": "passed",
         "message": "Entity names are unique within this plan."},
        {"code": "static_collider_overlap",
         "status": "warning" if "composite_static_colliders_overlap" in warning_codes else "passed",
         "message": "Review intersecting static collider bounds." if "composite_static_colliders_overlap" in warning_codes else "No substantial static collider overlap was detected."},
        {"code": "collider_shape_approximation",
         "status": "warning" if "composite_primitive_box_collider_approximation" in warning_codes else "passed",
         "message": "Curved primitives use approximate box colliders." if "composite_primitive_box_collider_approximation" in warning_codes else "No curved-primitive box approximation warning was detected."},
        {"code": "collider_minimum_inflation",
         "status": "warning" if "composite_collider_minimum_inflation" in warning_codes else "passed",
         "message": "One or more colliders exceed thin visual parts due to the engine minimum." if "composite_collider_minimum_inflation" in warning_codes else "No minimum collider inflation warning was detected."},
        {"code": "player_spawn_clearance",
         "status": "warning" if "player_spawn_inside_static_collider" in warning_codes else "passed",
         "message": "The player spawn intersects a static collider; review the spawn position." if "player_spawn_inside_static_collider" in warning_codes else "No player spawn overlap with static colliders was detected."},
        {"code": "path_clearance",
         "status": "warning" if "generated_path_obstructed" in warning_codes else "passed",
         "message": "One or more generated path segments intersect static obstacles." if "generated_path_obstructed" in warning_codes else "No generated path obstruction was detected."},
    ]
    # Heightfield scenes intended for outdoor play should include navigable routes
    # and at least one visual landmark cluster. This is advisory, not a hard reject:
    # terrain-only authoring remains possible, but incomplete environments are visible.
    has_generated_terrain = any(
        action.get("type") == "create_terrain" for action in composition_actions
    )
    if has_generated_terrain:
        composites = [
            action for action in composition_actions
            if action.get("type") == "create_composite"
        ]
        route_blueprints = [
            action for action in composites
            if isinstance(action.get("name"), str)
            and action["name"].casefold().startswith(("path", "trail"))
        ]
        landmark_blueprints = [
            action for action in composites
            if not (
                isinstance(action.get("name"), str)
                and action["name"].casefold().startswith(("path", "trail"))
            )
        ]
        # A label alone is not a route: require at least one visible, thin,
        # non-colliding horizontal cube segment. This remains a coarse geometry
        # heuristic and does not prove that the route is connected or walkable.
        has_route = any(
            any(
                part.get("primitive") == "cube"
                and part.get("collision") is False
                and isinstance(part.get("scale"), list)
                and len(part["scale"]) == 3
                and min(part["scale"]) <= 0.3
                and max(part["scale"][0], part["scale"][2]) >= 1.0
                for part in (blueprint.get("parts") or [])
            )
            for blueprint in route_blueprints
        )
        has_landmark_cluster = any(
            isinstance(blueprint.get("parts"), list)
            and len(blueprint["parts"]) > 0
            for blueprint in landmark_blueprints
        )
        missing_environment_elements = []
        if not has_route:
            missing_environment_elements.append("a named Path/Trail route blueprint")
        if not has_landmark_cluster:
            missing_environment_elements.append("at least one landmark or prop-cluster blueprint")
        has_playable_player = (
            any(action.get("type") == "create_scene" for action in actions)
            and any(
                action.get("type") == "create_entity"
                and isinstance(action.get("name"), str)
                and any(token in action["name"].casefold()
                        for token in ("player", "character", "jogador"))
                for action in actions
            )
        )
        if has_playable_player:
            def is_collidable_cube(part: dict) -> bool:
                return (
                    part.get("primitive") == "cube"
                    and part.get("collision") is True
                    and isinstance(part.get("scale"), list)
                    and len(part["scale"]) == 3
                )

            # A shelter must be one coherent blueprint. Do not let a floor in
            # one structure and unrelated wall fragments elsewhere satisfy the
            # survival-shelter check.
            has_complete_shelter_blueprint = any(
                any(
                    is_collidable_cube(part)
                    and part["scale"][1] <= 0.35
                    and part["scale"][0] >= 2.0
                    and part["scale"][2] >= 2.0
                    for part in (blueprint.get("parts") or [])
                )
                and sum(
                    1 for part in (blueprint.get("parts") or [])
                    if is_collidable_cube(part)
                    and part["scale"][1] >= 1.5
                    and max(part["scale"][0], part["scale"][2]) >= 1.0
                    and min(part["scale"][0], part["scale"][2]) <= 0.5
                ) >= 3
                for blueprint in composites
            )
            if not has_complete_shelter_blueprint:
                missing_environment_elements.append(
                    "a shelter blueprint with a solid floor and at least three wall sections"
                )
        checks.append({
            "code": "outdoor_environment_composition",
            "status": "warning" if missing_environment_elements else "passed",
            "message": (
                "Outdoor terrain composition needs review: "
                + ", ".join(missing_environment_elements) + "."
                if missing_environment_elements else
                "Terrain has a visible route and landmark cluster"
                + (" plus a coarse shelter structure." if has_playable_player else ".")
            ),
        })
    # A newly created scene that explicitly includes a player should be a usable
    # starting point, not merely a collection of entities. These are structural
    # checks only; runtime behavior is still covered by engine tests.
    if any(action.get("type") == "create_scene" for action in actions):
        player_names = {
            action.get("name")
            for action in actions
            if action.get("type") == "create_entity"
            and isinstance(action.get("name"), str)
            and any(token in action["name"].casefold()
                    for token in ("player", "character", "jogador"))
        }
        if player_names:
            has_player_mesh = any(
                action.get("type") in {"create_primitive", "set_mesh"}
                and action.get("entity_id") in player_names
                for action in actions
            )
            has_player_physics = any(
                action.get("type") == "set_physics"
                and action.get("entity_id") in player_names
                and action.get("is_static") is False
                and action.get("use_gravity") is True
                for action in actions
            )
            player_script_actions = [
                action for action in actions
                if action.get("type") in {"create_lua_script", "attach_lua_script", "update_lua_script"}
                and action.get("entity_id") in player_names
            ]
            has_player_script = bool(player_script_actions)
            # Inline scripts can be inspected. An attached file is treated as
            # externally authored because its contents are not in this plan.
            has_player_update_loop = any(
                action.get("type") == "attach_lua_script"
                or (
                    isinstance(action.get("script_content"), str)
                    and re.search(
                        r"\bfunction\s+OnUpdate\s*\(",
                        action["script_content"],
                    )
                )
                for action in player_script_actions
            )
            # Inline scripts are inspectable: an update loop alone is not
            # evidence of a controller. Require the documented movement and jump
            # APIs; external attached files remain opaque and are not guessed at.
            inline_player_scripts = [
                action["script_content"] for action in player_script_actions
                if isinstance(action.get("script_content"), str)
            ]
            player_script_source = "\n".join(inline_player_scripts)
            has_external_player_script = any(
                action.get("type") == "attach_lua_script"
                for action in player_script_actions
            )
            has_player_movement = has_external_player_script or (
                bool(re.search(r"\binput\s*\.\s*(?:is_action_down|was_action_pressed)\s*\(", player_script_source))
                and bool(re.search(r"\bphysics\s*\.\s*move_character\s*\(", player_script_source))
            )
            has_player_jump = has_external_player_script or (
                bool(re.search(r"\binput\s*\.\s*was_action_pressed\s*\(", player_script_source))
                and bool(re.search(r"\bphysics\s*\.\s*jump\s*\(", player_script_source))
            )
            configures_primary_camera = any(
                action.get("type") == "set_camera" and action.get("primary") is True
                for action in actions
            )
            disables_default_camera = any(
                action.get("type") == "set_camera"
                and action.get("entity_id") == "Main Camera"
                and action.get("primary") is False
                for action in actions
            )
            # The native editor seeds every new scene with a primary Main Camera.
            has_primary_camera = configures_primary_camera or not disables_default_camera
            primary_camera_entity_ids = {
                action.get("entity_id")
                for action in actions
                if action.get("type") == "set_camera"
                and action.get("primary") is True
                and isinstance(action.get("entity_id"), str)
            }
            if not primary_camera_entity_ids and not disables_default_camera:
                primary_camera_entity_ids.add("Main Camera")
            primary_camera_scripts = [
                action for action in actions
                if action.get("type") in {"create_lua_script", "attach_lua_script", "update_lua_script"}
                and action.get("entity_id") in primary_camera_entity_ids
            ]
            # Only validate a camera controller when the plan supplies one.
            # A scene may intentionally use the editor's default static camera.
            has_primary_camera_update_loop = any(
                action.get("type") == "attach_lua_script"
                or (
                    isinstance(action.get("script_content"), str)
                    and re.search(
                        r"\bfunction\s+OnUpdate\s*\(",
                        action["script_content"],
                    )
                )
                for action in primary_camera_scripts
            )
            has_static_world_collider = any(
                action.get("type") == "set_physics"
                and action.get("is_static") is True
                for action in actions
            )
            missing = []
            if not has_player_mesh:
                missing.append("visible player mesh")
            if not has_player_physics:
                missing.append("gravity-enabled dynamic player physics")
            if not has_player_script:
                missing.append("player Lua controller")
            elif not has_player_update_loop:
                missing.append("player Lua OnUpdate loop")
            elif not has_player_movement:
                missing.append("player movement input and physics.move_character call")
            elif not has_player_jump:
                missing.append("jump input and physics.jump call")
            if not has_primary_camera:
                missing.append("a primary camera")
            elif primary_camera_scripts and not has_primary_camera_update_loop:
                missing.append("primary camera Lua OnUpdate loop")
            if not has_static_world_collider:
                missing.append("static world collider")
            checks.append({
                "code": "playable_scene_structure",
                "status": "warning" if missing else "passed",
                "message": (
                    "Missing playable setup: " + ", ".join(missing) + "."
                    if missing else
                    "Player mesh, dynamic physics, Lua controller, primary camera, and static world collider are present."
                ),
            })

    warning_count = sum(check["status"] == "warning" for check in checks)
    return {
        "status": "review_required" if warning_count else "checks_passed",
        "action_count": len(actions),
        "action_counts": action_counts,
        "spatial_warning_count": len(spatial_warnings),
        "checks": checks,
        "spatial_warnings": spatial_warnings,
        "scope": (
            "Deterministic plan, collider, and optional playable-scene structure checks only. "
            "This report does not assess visual fidelity, artistic quality, navigation, "
            "or actual runtime behavior."
        ),
    }


class PlanRequest(BaseModel):
    actions: list[PlannedAction] = Field(min_length=1, max_length=1000)
    provider: Literal["mock", "openai", "ollama", "gemini"] = "mock"
    existing_static_colliders: list[dict] = Field(default_factory=list, max_length=500)
    scene_obstacle_context_complete: bool = True

class GeneratePlanRequest(BaseModel):
    provider: Literal["mock", "openai", "ollama", "gemini"] = "mock"

class ApprovalRequest(BaseModel):
    confirm: bool = False

class TaskRequest(BaseModel):
    project: str = Field(min_length=1, max_length=128)
    project_root: str | None = Field(default=None, max_length=1024)
    instruction: str = Field(min_length=1, max_length=8000)


class ProjectDiagnosisRequest(BaseModel):
    project_root: str | None = Field(default=None, max_length=1024)
    question: str = Field(default="Analise os problemas e riscos deste projeto.", min_length=1, max_length=2000)


class TestRunRequest(BaseModel):
    suite: Literal["all", "physics", "gameplay"] = "all"
    project_root: str | None = Field(default=None, max_length=1024)


class ProjectCheckRequest(BaseModel):
    suite: Literal["all", "physics"] = "all"
    project_root: str | None = Field(default=None, max_length=1024)
    question: str = Field(default="Analise o projeto e verifique os testes automatizados da engine.", min_length=1, max_length=2000)


class TestDiagnosisRequest(BaseModel):
    suite: Literal["all", "physics", "gameplay"]
    exit_code: int = Field(ge=0, le=255)
    stdout: str = Field(default="", max_length=20000)
    stderr: str = Field(default="", max_length=20000)

def project_path(name: str) -> Path:
    path = (WORKSPACE / name).resolve()
    if path == WORKSPACE or WORKSPACE not in path.parents:
        raise HTTPException(status_code=400, detail="Invalid project path")
    return path

def resolve_project_root(project_root: str) -> Path:
    candidate = Path(project_root)
    if not candidate.is_absolute():
        raise HTTPException(status_code=400, detail="Project root must be an absolute path")
    try:
        resolved = candidate.resolve(strict=True)
        workspace = WORKSPACE.resolve(strict=True)
    except OSError as exc:
        raise HTTPException(status_code=404, detail="Project root was not found") from exc
    if resolved != workspace and workspace not in resolved.parents:
        raise HTTPException(status_code=400, detail="Project root must stay inside AIGE_WORKSPACE")
    if not resolved.is_dir():
        raise HTTPException(status_code=404, detail="Project root is not a directory")
    return resolved


def task_project_root(task: dict) -> Path:
    configured = task.get("project_root")
    return resolve_project_root(configured) if isinstance(configured, str) and configured else project_path(task["project"])

def audit(event: dict):
    AUDIT.parent.mkdir(parents=True, exist_ok=True)
    record = {"time": datetime.now(timezone.utc).isoformat(), **event}
    with AUDIT.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record, ensure_ascii=False) + "\n")

def task_path(task_id: str) -> Path:
    if not re.fullmatch(r"task-[a-f0-9]{32}", task_id):
        raise HTTPException(status_code=400, detail="Invalid task id")
    return TASKS / f"{task_id}.json"

def read_task(task_id: str) -> dict:
    path = task_path(task_id)
    if not path.is_file():
        raise HTTPException(status_code=404, detail="Task not found")
    return json.loads(path.read_text(encoding="utf-8"))


def public_task_view(task: dict) -> dict:
    """Omit staged executable payloads from API responses while retaining progress metadata."""
    response = dict(task)
    staged = task.get("staged_batch_state")
    if isinstance(staged, dict):
        public_staged = {
            key: value for key, value in staged.items()
            if key not in {"editor_actions", "generated_assets"}
        }
        assets = staged.get("generated_assets")
        public_staged["generated_asset_count"] = len(assets) if isinstance(assets, dict) else 0
        response["staged_batch_state"] = public_staged
    return response

@app.get("/api/capabilities")
def get_capabilities():
    """Expose the same capability contract used by plan coverage validation."""
    return capability_catalog()


@app.get("/health")
def health():
    return {"status": "ok", "service": "aige-orchestrator", "version": "0.3.0"}

@app.get("/api/projects")
def projects():
    return {"projects": sorted(p.name for p in WORKSPACE.iterdir() if p.is_dir())}

@app.get("/api/projects/{project}/context")
def project_context(project: str):
    root = project_path(project)
    if not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    files = []
    for current, dirs, names in os.walk(root):
        dirs[:] = sorted(d for d in dirs if d not in IGNORED_DIRS)
        for name in sorted(names):
            candidate = Path(current) / name
            if candidate.suffix.lower() not in ALLOWED_CONTEXT_SUFFIXES:
                continue
            try:
                relative = candidate.relative_to(root).as_posix()
                size = candidate.stat().st_size
            except (OSError, ValueError):
                continue
            files.append({"path": relative, "size": size})
            if len(files) >= 500:
                return {"project": project, "files": files, "truncated": True}
    return {"project": project, "files": files, "truncated": False}


INSPECT_TEXT_SUFFIXES = {
    ".aige", ".scene", ".lua", ".obj", ".mtl", ".cpp", ".cc", ".c",
    ".hpp", ".h", ".json", ".md", ".txt", ".toml", ".ini", ".yaml",
    ".yml", ".xml", ".glsl", ".vert", ".frag"
}
INSPECT_ASSET_SUFFIXES = {
    ".png", ".jpg", ".jpeg", ".webp", ".bmp", ".tga", ".obj", ".mtl",
    ".fbx", ".gltf", ".glb", ".wav", ".ogg", ".mp3", ".ttf", ".otf"
}
INSPECT_IGNORED_DIRS = IGNORED_DIRS | {
    ".git", ".idea", ".vscode", "dist", "out", "target", "deps",
    "external", "third_party", "repair_backups"
}
INSPECT_SECRET_NAMES = {
    ".env", ".env.local", ".env.production", "id_rsa", "id_ed25519",
    "credentials.json", "secrets.json"
}
INSPECT_SENSITIVE_NAME = re.compile(
    r"(?i)(?:^|[._-])(?:credentials?|secrets?|tokens?|private[_-]?keys?)(?:[._-]|$)"
)
INSPECT_MAX_FILES = 150
INSPECT_MAX_DIRECTORIES = 500
INSPECT_MAX_SCANNED_FILES = 1000
INSPECT_MAX_FILE_BYTES = 12000
INSPECT_MAX_TOTAL_BYTES = 80000
INSPECT_SENSITIVE_ASSIGNMENT = re.compile(
    r"""(?i)(api[_-]?key|access[_-]?token|refresh[_-]?token|auth[_-]?token|client[_-]?secret|private[_-]?key|authorization|password)\s*["']?\s*[:=]"""
)

def build_project_relationships(files: list[dict]) -> dict:
    """Infer bounded, explicit file-to-file references from inspected project text."""
    known = {
        item["path"].replace(chr(92), "/").casefold(): item
        for item in files
        if isinstance(item.get("path"), str)
    }
    paths = list(known)
    edges = []
    seen = set()
    patterns = (
        ("cpp_include", re.compile(r'^\s*#\s*include\s*["<]([^">]+)[">]', re.MULTILINE)),
        ("lua_module", re.compile(r'''\b(?:require|dofile|loadfile)\s*\(\s*["']([^"']+)["']\s*\)''')),
        ("project_path", re.compile(r'''["']((?:Assets|Scenes|Scripts)/[^"'\s]+)["']''', re.IGNORECASE)),
    )

    def resolve(reference: str, kind: str):
        normalized = reference.replace(chr(92), "/").removeprefix("./").casefold()
        candidates = [normalized]
        if kind == "lua_module":
            module = normalized.replace(".", "/") if "/" not in normalized else normalized
            candidates = [module if module.endswith(".lua") else module + ".lua",
                          module + "/init.lua"]
        for candidate in candidates:
            if candidate in known:
                return known[candidate]["path"]
            matches = [path for path in paths if path.endswith("/" + candidate)]
            if len(matches) == 1:
                return known[matches[0]]["path"]
        return None

    for source in files:
        source_path = source.get("path")
        content = source.get("content")
        if not isinstance(source_path, str) or not isinstance(content, str):
            continue
        for kind, pattern in patterns:
            for match in pattern.finditer(content):
                target = resolve(match.group(1), kind)
                if not target or target == source_path:
                    continue
                edge = (source_path, target, kind)
                if edge in seen:
                    continue
                seen.add(edge)
                edges.append({"from": source_path, "to": target, "type": kind})
                if len(edges) >= 500:
                    return {"node_count": len(known), "edge_count": len(edges),
                            "edges": edges, "truncated": True}

    # Scene references are explicit serialized component fields, not code strings.
    # Resolve only against files already present in the bounded inspection manifest.
    for scene_file in files:
        scene_path = scene_file.get("path")
        summary = scene_file.get("scene_summary")
        if not isinstance(scene_path, str) or not isinstance(summary, dict) or not summary.get("valid"):
            continue
        for entity in summary.get("entities", []):
            if not isinstance(entity, dict):
                continue
            references = (
                ("scene_mesh", entity.get("mesh")),
                ("scene_texture", (entity.get("material") or {}).get("texture")
                 if isinstance(entity.get("material"), dict) else None),
                ("scene_script", (entity.get("script") or {}).get("path")
                 if isinstance(entity.get("script"), dict) else None),
            )
            for kind, reference in references:
                if not isinstance(reference, str) or not reference:
                    continue
                # Scene asset paths must remain relative and cannot traverse directories.
                normalized = reference.replace(chr(92), "/")
                parts = normalized.split("/")
                if normalized.startswith("/") or any(part in ("", ".", "..") for part in parts):
                    continue
                target = resolve(normalized, "project_path")
                if not target or target == scene_path:
                    continue
                edge = (scene_path, target, kind)
                if edge in seen:
                    continue
                seen.add(edge)
                edges.append({
                    "from": scene_path, "to": target, "type": kind,
                    "entity_id": entity.get("id"), "entity_name": entity.get("name"),
                })
                if len(edges) >= 500:
                    return {"node_count": len(known), "edge_count": len(edges),
                            "edges": edges, "truncated": True}

    nodes = [
        {"path": item["path"], "category": item.get("category", "unknown")}
        for item in files if isinstance(item.get("path"), str)
    ]
    return {
        "node_count": len(nodes),
        "edge_count": len(edges),
        "nodes": nodes,
        "edges": edges,
        "truncated": False,
    }



def parse_aige_scene(content: str) -> dict:
    """Read the versioned AIGE_SCENE format without executing or loading it."""
    import shlex
    result = {"format": "AIGE_SCENE", "valid": False, "version": None,
              "entity_count": 0, "entities": [], "entities_truncated": False, "component_counts": {}, "errors": []}
    if not isinstance(content, str) or len(content.encode("utf-8")) > INSPECT_MAX_FILE_BYTES:
        result["errors"] = ["scene_content_unavailable_or_too_large"]
        return result
    lines = [line.strip() for line in content.splitlines() if line.strip()]
    if len(lines) < 2:
        result["errors"] = ["missing_scene_header_or_metadata"]
        return result
    try:
        header, metadata = shlex.split(lines[0]), shlex.split(lines[1])
        if len(header) != 2 or header[0] != "AIGE_SCENE":
            raise ValueError("invalid_header")
        version = int(header[1])
        if version not in range(1, 10):
            raise ValueError("unsupported_version")
        if version == 1:
            if len(metadata) != 1: raise ValueError("invalid_metadata")
            count, next_id = int(metadata[0]), int(metadata[0]) + 1
        else:
            if len(metadata) != 2: raise ValueError("invalid_metadata")
            next_id, count = map(int, metadata)
        if count < 0 or count > 100000 or next_id < 1:
            raise ValueError("invalid_entity_count_or_next_id")
        if len(lines) != count + 2:
            raise ValueError("entity_line_count_mismatch")
        entities, totals, seen_ids = [], {}, set()
        for index, line in enumerate(lines[2:]):
            tokens, cursor = shlex.split(line), 0
            def take():
                nonlocal cursor
                if cursor >= len(tokens): raise ValueError("truncated_entity_record")
                value = tokens[cursor]; cursor += 1
                return value
            def number():
                value = float(take())
                if not math.isfinite(value): raise ValueError("non_finite_number")
                return value
            def flag():
                value = int(take())
                if value not in (0, 1): raise ValueError("invalid_boolean_flag")
                return bool(value)
            entity_id = index + 1 if version == 1 else int(take())
            name = take()
            if not name or len(name) > 127: raise ValueError("invalid_entity_name")
            position, rotation, scale = ([number() for _ in range(3)],
                                         [number() for _ in range(3)],
                                         [number() for _ in range(3)])
            if any(value <= 0 for value in scale): raise ValueError("invalid_entity_scale")
            if entity_id < 1 or entity_id in seen_ids: raise ValueError("invalid_or_duplicate_entity_id")
            seen_ids.add(entity_id)
            entity = {"id": entity_id, "name": name,
                      "transform": {"position": position, "rotation": rotation, "scale": scale},
                      "components": ["Transform"]}
            if version >= 3:
                mesh_path = take()
                if mesh_path:
                    entity["mesh"] = mesh_path; entity["components"].append("Mesh")
            if version >= 4 and flag():
                material = {"base_color": [number() for _ in range(3)],
                            "roughness": number(), "metallic": number()}
                if version >= 5: material["texture"] = take()
                entity["material"] = material; entity["components"].append("Material")
            if version >= 6 and flag():
                physics = {"half_extents": [number() for _ in range(3)],
                           "mass": number(), "restitution": number(),
                           "velocity": [number() for _ in range(3)],
                           "use_gravity": flag(), "static": flag()}
                if version >= 8:
                    physics["is_ramp"] = flag()
                    axis = int(take())
                    if axis not in (0, 1): raise ValueError("invalid_ramp_axis")
                    physics["ramp_axis"] = "X" if axis == 0 else "Z"
                    physics["ramp_rises_positive"] = flag()
                entity["physics"] = physics; entity["components"].append("Physics")
            if version >= 7 and flag():
                entity["script"] = {"path": take(), "enabled": flag()}
                entity["components"].append("Script")
            if version >= 9:
                if flag():
                    entity["camera"] = {"vertical_fov_degrees": number(),
                                        "near_plane": number(), "far_plane": number(),
                                        "primary": flag()}
                    entity["components"].append("Camera")
                if flag():
                    entity["directional_light"] = {"color": [number() for _ in range(3)],
                                                   "intensity": number()}
                    entity["components"].append("DirectionalLight")
            if cursor != len(tokens): raise ValueError("unexpected_entity_record_data")
            for component in entity["components"]:
                totals[component] = totals.get(component, 0) + 1
            if len(entities) < 100:
                entities.append(entity)
        if version >= 2 and seen_ids and max(seen_ids) >= next_id:
            raise ValueError("next_entity_id_not_after_existing_ids")
        result.update({"valid": True, "version": version, "next_entity_id": next_id,
                       "entity_count": count, "entities": entities,
                       "entities_truncated": count > len(entities), "component_counts": totals, "errors": []})
    except (ValueError, TypeError, IndexError) as error:
        result["errors"] = [str(error)[:120]]
    return result


def add_structured_scene_summaries(files: list[dict]) -> list[dict]:
    """Attach parsed metadata for readable native AIGE scene files."""
    for item in files:
        if item.get("category") == "scene" and item.get("path", "").lower().endswith(".aige"):
            content = item.get("content")
            if isinstance(content, str):
                item["scene_summary"] = parse_aige_scene(content)
            else:
                item["scene_summary"] = {
                    "format": "AIGE_SCENE", "valid": False, "entity_count": 0,
                    "entities": [], "entities_truncated": False, "component_counts": {},
                    "errors": [item.get("content_omitted", "scene_content_unavailable")],
                }
    return files



def inspect_project_files(root: Path) -> dict:
    """Build a bounded, read-only project manifest and include safe text source."""
    files = []
    counts = {}
    total_text_bytes = 0
    truncated = False
    scanned = 0
    visited_directories = 0

    for current, dirs, names in os.walk(root, topdown=True, followlinks=False):
        visited_directories += 1
        if visited_directories > INSPECT_MAX_DIRECTORIES:
            truncated = True
            break
        current_path = Path(current)
        safe_dirs = []
        for directory in sorted(dirs):
            candidate_dir = current_path / directory
            if directory in INSPECT_IGNORED_DIRS or candidate_dir.is_symlink():
                continue
            try:
                resolved_dir = candidate_dir.resolve(strict=True)
                if resolved_dir == root or root in resolved_dir.parents:
                    safe_dirs.append(directory)
            except (OSError, ValueError):
                continue
        dirs[:] = safe_dirs

        for name in sorted(names):
            scanned += 1
            if scanned > INSPECT_MAX_SCANNED_FILES:
                truncated = True
                break
            candidate = current_path / name
            if (candidate.is_symlink() or name.lower() in INSPECT_SECRET_NAMES or
                    name.lower().startswith(".env") or INSPECT_SENSITIVE_NAME.search(name) or
                    candidate.suffix.lower() in {".pem", ".p12", ".pfx", ".keystore", ".key", ".asc"}):
                continue
            suffix = candidate.suffix.lower()
            if suffix not in ALLOWED_CONTEXT_SUFFIXES and suffix not in INSPECT_ASSET_SUFFIXES and suffix not in INSPECT_TEXT_SUFFIXES:
                continue
            try:
                resolved = candidate.resolve(strict=True)
                if root not in resolved.parents or not resolved.is_file():
                    continue
                size = resolved.stat().st_size
                relative = resolved.relative_to(root).as_posix()
            except (OSError, ValueError):
                continue

            category = (
                "script" if suffix == ".lua" else
                "source" if suffix in {".cpp", ".cc", ".c", ".hpp", ".h"} else
                "scene" if suffix in {".scene", ".aige"} else
                "asset" if suffix in INSPECT_ASSET_SUFFIXES else
                "documentation" if suffix in {".md", ".txt"} else
                "configuration"
            )
            counts[category] = counts.get(category, 0) + 1
            item = {"path": relative, "size": size, "category": category}
            if suffix in INSPECT_TEXT_SUFFIXES:
                if size <= INSPECT_MAX_FILE_BYTES and total_text_bytes + size <= INSPECT_MAX_TOTAL_BYTES:
                    try:
                        with resolved.open("rb") as handle:
                            raw = handle.read(INSPECT_MAX_FILE_BYTES + 1)
                        if len(raw) > INSPECT_MAX_FILE_BYTES:
                            item["content_omitted"] = "size_limit"
                            truncated = True
                        else:
                            content = raw.decode("utf-8")
                            if INSPECT_SENSITIVE_ASSIGNMENT.search(content):
                                item["content_omitted"] = "sensitive_content"
                            else:
                                item["content"] = content
                                total_text_bytes += len(raw)
                    except UnicodeError:
                        item["content_omitted"] = "not_utf8_text"
                        truncated = True
                    except OSError:
                        item["content_omitted"] = "unreadable"
                        truncated = True
                else:
                    item["content_omitted"] = "size_limit"
                    truncated = True
            files.append(item)
            if len(files) >= INSPECT_MAX_FILES:
                truncated = True
                break
        if len(files) >= INSPECT_MAX_FILES:
            break

    return {
        "file_count": len(files),
        "text_bytes_included": total_text_bytes,
        "counts_by_category": counts,
        "files": files,
        "truncated": truncated,
    }


@app.get("/api/projects/{project}/inspect")
def inspect_project(project: str):
    """Return a bounded, read-only manifest and source snapshot for AI project understanding."""
    root = project_path(project)
    if not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    result = inspect_project_files(root)
    add_structured_scene_summaries(result["files"])
    result["relationships"] = build_project_relationships(result["files"])
    audit({
        "event": "project_inspected",
        "project": project,
        "file_count": result["file_count"],
        "text_bytes_included": result["text_bytes_included"],
        "truncated": result["truncated"],
    })
    return {"project": project, **result}




def diagnose_project_structure(files: list[dict], relationships: dict) -> dict:
    """Produce deterministic, read-only scene and resource diagnostics."""
    findings = []
    scenes = [item for item in files if item.get("category") == "scene"
              and item.get("path", "").lower().endswith(".aige")]
    edges = relationships.get("edges", []) if isinstance(relationships, dict) else []
    linked = {
        (edge.get("from"), edge.get("entity_id"), edge.get("type"))
        for edge in edges if isinstance(edge, dict)
    }

    if not scenes:
        findings.append({
            "severity": "warning", "code": "project_has_no_native_scene",
            "path": None, "entity_id": None, "entity_name": None,
            "message": "No native .aige scene was found in the inspected project.",
            "recommendation": "Create or add a scene in the project's Scenes folder.",
        })

    for scene in scenes:
        path = scene.get("path")
        summary = scene.get("scene_summary")
        if not isinstance(summary, dict) or not summary.get("valid"):
            errors = summary.get("errors", []) if isinstance(summary, dict) else []
            findings.append({
                "severity": "error", "code": "invalid_scene",
                "path": path, "entity_id": None, "entity_name": None,
                "message": "The scene could not be parsed: " + ", ".join(str(x) for x in errors[:3]),
                "recommendation": "Review the scene format and repair the malformed or unsupported records.",
            })
            continue

        counts = summary.get("component_counts", {})
        if counts.get("Camera", 0) == 0:
            findings.append({
                "severity": "warning", "code": "scene_without_camera",
                "path": path, "entity_id": None, "entity_name": None,
                "message": "This scene has no camera component.",
                "recommendation": "Add a camera and mark the intended game camera as primary.",
            })

        for entity in summary.get("entities", []):
            if not isinstance(entity, dict):
                continue
            entity_id = entity.get("id")
            entity_name = entity.get("name")
            checks = (
                ("mesh", "scene_mesh", "unresolved_mesh_reference", "Mesh"),
                ("script", "scene_script", "unresolved_script_reference", "Script"),
            )
            for field, edge_type, code, label in checks:
                reference = entity.get(field)
                if field == "script" and isinstance(reference, dict):
                    reference = reference.get("path")
                if isinstance(reference, str) and reference and (path, entity_id, edge_type) not in linked:
                    findings.append({
                        "severity": "error", "code": code,
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Entity '{entity_name}' references a {label} resource that was not resolved in the inspected project: {reference}",
                        "recommendation": f"Check that the {label.lower()} file exists inside the project and that its relative path is correct.",
                    })

            physics = entity.get("physics")
            if isinstance(physics, dict):
                extents = physics.get("half_extents", [])
                if isinstance(extents, list) and len(extents) == 3 and any(
                    not isinstance(value, (int, float)) or value <= 0 for value in extents
                ):
                    findings.append({
                        "severity": "error", "code": "invalid_physics_half_extents",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Entity '{entity_name}' has a physics collider with a non-positive half extent.",
                        "recommendation": "Set all three collider half extents to positive values that match the object dimensions.",
                    })
                mass = physics.get("mass")
                if not physics.get("static") and isinstance(mass, (int, float)) and mass <= 0:
                    findings.append({
                        "severity": "error", "code": "invalid_dynamic_body_mass",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Dynamic entity '{entity_name}' has a non-positive mass.",
                        "recommendation": "Give dynamic bodies a positive mass; use a static body for immovable geometry.",
                    })
                restitution = physics.get("restitution")
                if isinstance(restitution, (int, float)) and not 0 <= restitution <= 1:
                    findings.append({
                        "severity": "warning", "code": "physics_restitution_out_of_range",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Entity '{entity_name}' has restitution outside the supported 0 to 1 range.",
                        "recommendation": "Clamp restitution to a value between 0 (no bounce) and 1 (fully elastic).",
                    })
                velocity = physics.get("velocity", [])
                if physics.get("static") and isinstance(velocity, list) and any(
                    isinstance(value, (int, float)) and abs(value) > 1e-6 for value in velocity
                ):
                    findings.append({
                        "severity": "warning", "code": "static_body_has_velocity",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Static entity '{entity_name}' stores a non-zero velocity.",
                        "recommendation": "Clear the velocity or make the body dynamic if it should move.",
                    })
                if physics.get("is_ramp") and not physics.get("static"):
                    findings.append({
                        "severity": "error", "code": "physics_ramp_must_be_static",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Ramp entity '{entity_name}' is configured as a dynamic body.",
                        "recommendation": "Mark ramp geometry as static; the engine rejects dynamic ramp components.",
                    })

            camera = entity.get("camera")
            if isinstance(camera, dict):
                fov = camera.get("vertical_fov_degrees")
                near = camera.get("near_plane")
                far = camera.get("far_plane")
                if isinstance(fov, (int, float)) and not 1 <= fov <= 179:
                    findings.append({
                        "severity": "error", "code": "camera_fov_out_of_range",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Camera '{entity_name}' has a field of view outside 1 to 179 degrees.",
                        "recommendation": "Set the vertical field of view to a value between 1 and 179 degrees.",
                    })
                if (isinstance(near, (int, float)) and isinstance(far, (int, float))
                        and (near < 0.001 or far <= near)):
                    findings.append({
                        "severity": "error", "code": "invalid_camera_clip_planes",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Camera '{entity_name}' has invalid near/far clipping planes.",
                        "recommendation": "Use near >= 0.001 and far greater than near.",
                    })
                if isinstance(far, (int, float)) and far > 1000000.0:
                    findings.append({
                        "severity": "error", "code": "camera_far_plane_too_large",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Camera '{entity_name}' has a far clipping plane above the engine limit.",
                        "recommendation": "Reduce far_plane to at most 1000000 while keeping it greater than near_plane.",
                    })

            light = entity.get("directional_light")
            if isinstance(light, dict):
                color = light.get("color", [])
                intensity = light.get("intensity")
                if (isinstance(color, list) and len(color) == 3 and any(
                    not isinstance(value, (int, float)) or value < 0.0 or value > 1.0 for value in color
                )) or (isinstance(intensity, (int, float)) and not 0.0 <= intensity <= 100.0):
                    findings.append({
                        "severity": "error", "code": "directional_light_values_out_of_range",
                        "path": path, "entity_id": entity_id, "entity_name": entity_name,
                        "message": f"Directional light '{entity_name}' has color or intensity outside engine limits.",
                        "recommendation": "Keep each color channel between 0 and 1 and intensity between 0 and 100.",
                    })

            material = entity.get("material")
            texture = material.get("texture") if isinstance(material, dict) else None
            if isinstance(texture, str) and texture and (path, entity_id, "scene_texture") not in linked:
                findings.append({
                    "severity": "error", "code": "unresolved_texture_reference",
                    "path": path, "entity_id": entity_id, "entity_name": entity_name,
                    "message": f"Entity '{entity_name}' references a texture that was not resolved in the inspected project: {texture}",
                    "recommendation": "Check that the texture file exists inside the project and that its relative path is correct.",
                })

    # Attach deterministic, non-applying repair previews to findings where a
    # conservative value can be proposed without guessing object dimensions.
    entities_by_key = {}
    for scene in scenes:
        summary = scene.get("scene_summary")
        if not isinstance(summary, dict):
            continue
        for entity in summary.get("entities", []):
            if isinstance(entity, dict):
                entities_by_key[(scene.get("path"), entity.get("id"))] = entity

    for finding in findings:
        entity = entities_by_key.get((finding.get("path"), finding.get("entity_id")), {})
        code = finding["code"]
        proposal = None
        physics = entity.get("physics", {}) if isinstance(entity, dict) else {}
        camera = entity.get("camera", {}) if isinstance(entity, dict) else {}
        if code == "invalid_dynamic_body_mass":
            proposal = {"component": "Physics", "field": "mass", "current": physics.get("mass"),
                        "suggested": 1.0, "reason": "Generic positive starting value; tune for the object's scale."}
        elif code == "physics_restitution_out_of_range":
            current = physics.get("restitution")
            proposal = {"component": "Physics", "field": "restitution", "current": current,
                        "suggested": min(1.0, max(0.0, current)),
                        "reason": "Clamp to the supported 0–1 interval."}
        elif code == "static_body_has_velocity":
            proposal = {"component": "Physics", "field": "velocity",
                        "current": physics.get("velocity"), "suggested": [0.0, 0.0, 0.0],
                        "reason": "Static bodies should not retain movement velocity."}
        elif code == "camera_fov_out_of_range":
            current = camera.get("vertical_fov_degrees")
            proposal = {"component": "Camera", "field": "vertical_fov_degrees",
                        "current": current, "suggested": min(179.0, max(1.0, current)),
                        "reason": "Clamp to the supported 1–179 degree interval."}
        elif code == "invalid_camera_clip_planes":
            near, far = camera.get("near_plane"), camera.get("far_plane")
            suggested_near = max(0.001, near)
            suggested_far = max(far, suggested_near + 0.001)
            proposal = {"component": "Camera", "field": "near_plane/far_plane",
                        "current": {"near_plane": near, "far_plane": far},
                        "suggested": {"near_plane": suggested_near, "far_plane": suggested_far},
                        "reason": "Keep near at least 0.001 and far strictly greater than near."}
        elif code == "camera_far_plane_too_large":
            near_plane = camera.get("near_plane")
            can_suggest_limit = isinstance(near_plane, (int, float)) and near_plane < 1000000.0
            proposal = {"component": "Camera", "field": "far_plane",
                        "current": camera.get("far_plane"),
                        "suggested": 1000000.0 if can_suggest_limit else None,
                        "reason": ("The engine camera component caps far_plane at 1000000."
                                   if can_suggest_limit else
                                   "The near_plane is already at or above the engine far-plane limit; adjust both clipping planes manually.")}
        elif code == "invalid_physics_half_extents":
            proposal = {"component": "Physics", "field": "half_extents",
                        "current": physics.get("half_extents"), "suggested": None,
                        "reason": "Collider dimensions depend on the mesh; choose positive values matching its geometry."}
        if proposal is not None:
            finding["repair_preview"] = {
                **proposal,
                "automatic_application": False,
                "requires_user_approval": True,
            }

    counts = {
        severity: sum(1 for item in findings if item["severity"] == severity)
        for severity in ("error", "warning", "info")
    }
    return {
        "finding_count": len(findings),
        "counts_by_severity": counts,
        "findings": findings,
        "analysis_scope": "bounded_read_only_project_manifest",
    }


@app.get("/api/projects/{project}/diagnose")
def diagnose_project(project: str):
    """Find deterministic scene/resource problems without running or modifying the project."""
    root = project_path(project)
    if not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    inspected = inspect_project_files(root)
    add_structured_scene_summaries(inspected["files"])
    relationships = build_project_relationships(inspected["files"])
    diagnosis = diagnose_project_structure(inspected["files"], relationships)
    audit({
        "event": "project_diagnosed",
        "project": project,
        "finding_count": diagnosis["finding_count"],
        "error_count": diagnosis["counts_by_severity"]["error"],
        "warning_count": diagnosis["counts_by_severity"]["warning"],
        "truncated": inspected["truncated"],
    })
    return {
        "project": project,
        "diagnosis": diagnosis,
        "inspected_file_count": inspected["file_count"],
        "inspection_truncated": inspected["truncated"],
        "relationships": {
            "node_count": relationships["node_count"],
            "edge_count": relationships["edge_count"],
            "truncated": relationships["truncated"],
        },
    }




@app.post("/api/projects/{project}/diagnose/ai")
def diagnose_project_with_ai(project: str, request: ProjectDiagnosisRequest):
    """Ask the configured model to explain bounded project evidence; read-only."""
    root = resolve_project_root(request.project_root) if request.project_root else project_path(project)
    if not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    inspected = inspect_project_files(root)
    add_structured_scene_summaries(inspected["files"])
    relationships = build_project_relationships(inspected["files"])
    structural = diagnose_project_structure(inspected["files"], relationships)
    try:
        diagnosis = diagnose_project_context(
            request.question, structural, inspected["files"], relationships
        )
    except ProviderError as exc:
        raise HTTPException(status_code=503, detail=str(exc)) from exc

    required = {"summary", "likely_causes", "evidence", "recommended_checks", "needs_runtime_test"}
    if (
        not isinstance(diagnosis, dict)
        or set(diagnosis) != required
        or not isinstance(diagnosis["summary"], str)
        or not isinstance(diagnosis["likely_causes"], list)
        or not all(isinstance(item, str) for item in diagnosis["likely_causes"])
        or not isinstance(diagnosis["evidence"], list)
        or not all(
            isinstance(item, dict)
            and set(item) == {"path", "detail"}
            and isinstance(item["path"], str)
            and isinstance(item["detail"], str)
            for item in diagnosis["evidence"]
        )
        or not isinstance(diagnosis["recommended_checks"], list)
        or not all(isinstance(item, str) for item in diagnosis["recommended_checks"])
        or not isinstance(diagnosis["needs_runtime_test"], bool)
    ):
        raise HTTPException(status_code=502, detail="AI provider returned an invalid project diagnosis")

    known_paths = {item.get("path") for item in inspected["files"]}
    if any(item["path"] not in known_paths for item in diagnosis["evidence"]):
        raise HTTPException(status_code=502, detail="AI provider cited a file outside the inspected project")

    audit({
        "event": "project_ai_diagnosed",
        "project": project,
        "finding_count": structural["finding_count"],
        "evidence_count": len(diagnosis["evidence"]),
        "inspection_truncated": inspected["truncated"],
    })
    return {
        "project": project,
        "structural_diagnosis": structural,
        "ai_diagnosis": diagnosis,
        "inspected_file_count": inspected["file_count"],
        "inspection_truncated": inspected["truncated"],
    }


@app.post("/api/projects/current/check")
@app.post("/api/projects/{project}/check")
def check_project_and_engine(project: str, request: ProjectCheckRequest):
    """Combine read-only project diagnosis with the fixed, allowlisted CTest suite."""
    # Reuse the validated project diagnosis path; it never executes project code.
    project_result = diagnose_project_with_ai(
        project, ProjectDiagnosisRequest(project_root=request.project_root, question=request.question)
    )

    # Only the preconfigured CTest suite can run. The project itself is never launched.
    test_result = run_allowlisted_tests(TestRunRequest(suite=request.suite, project_root=request.project_root))
    test_diagnosis = None
    if test_result["status"] != "passed":
        try:
            test_diagnosis = diagnose_test_result(
                test_result["suite"], test_result["exit_code"],
                structured_test_output(test_result), test_result["stderr"]
            )
        except ProviderError as exc:
            test_diagnosis = {
                "status": "unavailable",
                "message": str(exc),
                "needs_human_review": True,
            }

    audit({
        "event": "project_checked",
        "project": project,
        "suite": request.suite,
        "test_status": test_result["status"],
        "test_exit_code": test_result["exit_code"],
        "ai_test_diagnosis_available": test_diagnosis is not None
            and test_diagnosis.get("status") != "unavailable",
    })
    return {
        "project": project,
        "project_diagnosis": project_result,
        "test_status": test_result["status"],
        "test_run": test_result,
        "test_diagnosis": test_diagnosis,
        "repair_created": False,
        "next_step": (
            "Review the diagnosis. If tests failed, use the guarded repair proposal flow; "
            "no source changes were made."
        ) if test_result["status"] != "passed" else "Project analysis and automated tests completed; no source changes were made.",
    }


def parse_ctest_results(stdout: str, stderr: str = "") -> dict:
    """Extract bounded per-test outcomes from CTest's human-readable output."""
    combined = (stdout or "") + "\n" + (stderr or "")
    pattern = re.compile(
        r"^\s*(\d+)/(\d+)\s+Test\s+#(\d+):\s+(.+?)\s+\.{3,}\s*"
        r"(?:\*{3})?\s*(Passed|Failed|Not Run|Timeout)(?:\s+([0-9]+(?:\.[0-9]+)?)\s+sec)?\s*$",
        re.IGNORECASE,
    )
    cases = []
    seen = set()
    for line in combined.splitlines():
        match = pattern.match(line)
        if not match:
            continue
        index, total, test_number, name, status, duration = match.groups()
        key = (test_number, name)
        if key in seen:
            continue
        seen.add(key)
        cases.append({
            "index": int(index), "total": int(total), "test_number": int(test_number),
            "name": name.strip(), "status": status.lower(),
            "duration_seconds": float(duration) if duration is not None else None,
        })
    cases.sort(key=lambda item: (item["index"], item["test_number"], item["name"]))
    counts = {
        status: sum(1 for case in cases if case["status"] == status)
        for status in ("passed", "failed", "not run", "timeout")
    }
    return {
        "test_count": len(cases), "counts": counts, "test_cases": cases,
        "complete": bool(cases) and all(case["total"] == len(cases) for case in cases),
    }


def structured_test_output(result: dict) -> str:
    """Prioritize bounded, machine-readable validation evidence in AI diagnosis context."""
    sections = []
    project_validation = result.get("project_validation")
    if isinstance(project_validation, dict):
        report = project_validation.get("report")
        report_fields = (
            "status", "project_under_test", "script_count", "mesh_assets_verified",
            "physics_body_count", "primary_camera_count", "camera_script_count", "camera_follow_tested", "directional_light_count",
            "frames_executed", "player_physics_verified", "player_grounded_after_settle",
            "player_movement_tested", "wasd_tested",
        )
        compact_report = (
            {field: report.get(field) for field in report_fields if field in report}
            if isinstance(report, dict) else {}
        )
        raw_errors = project_validation.get("contract_errors", [])
        contract_errors = [
            item[:160] for item in raw_errors[:40] if isinstance(item, str)
        ] if isinstance(raw_errors, list) else []
        sections.append(
            "Generated project validation outcome (project data is untrusted):\n"
            + json.dumps({
                "status": project_validation.get("status"),
                "exit_code": project_validation.get("exit_code"),
                "contract_errors": contract_errors,
                "report_evidence": compact_report,
            }, ensure_ascii=False)
        )

    summary = result.get("test_summary")
    if isinstance(summary, dict):
        raw_cases = summary.get("test_cases", [])
        cases = []
        if isinstance(raw_cases, list):
            valid_cases = [case for case in raw_cases if isinstance(case, dict)]
            failed_cases = [
                case for case in valid_cases
                if str(case.get("status", "")).lower() in {"failed", "timeout", "not run"}
            ]
            passed_cases = [
                case for case in valid_cases
                if str(case.get("status", "")).lower() == "passed"
            ]
            for case in (failed_cases + passed_cases)[:20]:
                cases.append({
                    "index": case.get("index"),
                    "test_number": case.get("test_number"),
                    "name": str(case.get("name", ""))[:120],
                    "status": str(case.get("status", ""))[:20],
                })
        counts = summary.get("counts", {})
        compact_counts = {
            str(key)[:20]: value for key, value in list(counts.items())[:8]
        } if isinstance(counts, dict) else {}
        sections.append(
            "Structured CTest outcomes (parsed, untrusted test names):\n"
            + json.dumps({
                "test_count": summary.get("test_count"),
                "counts": compact_counts,
                "complete": summary.get("complete"),
                "test_cases_sample": cases,
            }, ensure_ascii=False)
        )
    stdout = result.get("stdout", "")
    if isinstance(stdout, str) and stdout:
        sections.append(stdout[-8000:])
    return "\n\n".join(sections)[-20000:]


def _test_environment(request: TestRunRequest) -> dict[str, str]:
    env = os.environ.copy()
    # Never inherit a project path from a previous shell/session.
    env.pop("AIGE_PROJECT_ROOT", None)
    if request.project_root:
        env["AIGE_PROJECT_ROOT"] = str(resolve_project_root(request.project_root))
    return env


def run_allowlisted_tests(request: TestRunRequest):
    """Run only the repository's preconfigured CTest suite; never accepts shell commands."""
    build_dir = TEST_BUILD_DIR.resolve()
    test_manifest = build_dir / "CTestTestfile.cmake"
    if not build_dir.is_dir() or not test_manifest.is_file():
        raise HTTPException(
            status_code=409,
            detail="AIGE test build not found. Configure and compile engine/CMakeLists.txt first.",
        )

    ctest = shutil.which("ctest")
    if not ctest:
        raise HTTPException(status_code=503, detail="CTest was not found on PATH.")

    command = [ctest, "--test-dir", str(build_dir), "--output-on-failure"]
    if request.suite == "physics":
        command.extend(["-R", "^aige_physics_tests$"])
    elif request.suite == "gameplay":
        command.extend(["-R", "^aige_(physics_tests|lua_runtime_tests|script_system_tests|playable_project_integration_tests)$"])

    started = datetime.now(timezone.utc)
    try:
        completed = subprocess.run(
            command,
            cwd=str(build_dir),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=TEST_TIMEOUT_SECONDS,
            check=False,
            shell=False,
            env=_test_environment(request),
        )
    except subprocess.TimeoutExpired as exc:
        stdout = exc.stdout or ""
        stderr = exc.stderr or ""
        if isinstance(stdout, bytes):
            stdout = stdout.decode("utf-8", errors="replace")
        if isinstance(stderr, bytes):
            stderr = stderr.decode("utf-8", errors="replace")
        audit({"event": "tests_timed_out", "suite": request.suite})
        raise HTTPException(
            status_code=504,
            detail={
                "status": "timeout",
                "suite": request.suite,
                "timeout_seconds": TEST_TIMEOUT_SECONDS,
                "stdout": stdout[-20000:],
                "stderr": stderr[-20000:],
            },
        ) from exc

    duration = (datetime.now(timezone.utc) - started).total_seconds()
    stdout = completed.stdout[-20000:]
    stderr = completed.stderr[-20000:]
    result = {
        "status": "passed" if completed.returncode == 0 else "failed",
        "suite": request.suite,
        "exit_code": completed.returncode,
        "duration_seconds": round(duration, 3),
        "stdout": stdout,
        "stderr": stderr,
        "test_summary": parse_ctest_results(stdout, stderr),
    }
    audit({
        "event": "tests_completed",
        "suite": request.suite,
        "status": result["status"],
        "exit_code": completed.returncode,
        "duration_seconds": result["duration_seconds"],
    })
    return result


@app.post("/api/tests/run")
def run_tests(request: TestRunRequest):
    """Run an allowlisted CTest suite for the active project."""
    return run_allowlisted_tests(request)


def run_engine_build_and_tests(request: TestRunRequest) -> dict:
    """Configure and build only the fixed AIGE CMake project, then run an allowlisted CTest suite."""
    cmake = shutil.which("cmake")
    if not cmake:
        raise HTTPException(status_code=503, detail="CMake was not found on PATH.")

    engine_root = (BASE / "engine").resolve()
    configure = [cmake, "-S", str(engine_root), "-B", str(TEST_BUILD_DIR)]
    if os.name == "nt":
        configure.extend(["-A", "x64"])
    build = [
        cmake, "--build", str(TEST_BUILD_DIR),
        "--config", "Release", "--parallel", "4",
    ]
    phases = []
    combined_stdout = []
    combined_stderr = []
    started = datetime.now(timezone.utc)

    for phase, command in (("configure", configure), ("build", build)):
        phase_started = datetime.now(timezone.utc)
        try:
            completed = subprocess.run(
                command, cwd=str(BASE), capture_output=True, text=True,
                encoding="utf-8", errors="replace", timeout=BUILD_TIMEOUT_SECONDS,
                check=False, shell=False,
            )
        except subprocess.TimeoutExpired as exc:
            stdout = exc.stdout or ""
            stderr = exc.stderr or ""
            if isinstance(stdout, bytes):
                stdout = stdout.decode("utf-8", errors="replace")
            if isinstance(stderr, bytes):
                stderr = stderr.decode("utf-8", errors="replace")
            combined_stdout.append(f"[{phase}]\n{stdout[-20000:]}")
            combined_stderr.append(f"[{phase}]\n{stderr[-20000:]}")
            build_result = {
                "status": "failed", "phase": phase, "exit_code": 124,
                "timeout_seconds": BUILD_TIMEOUT_SECONDS,
                "duration_seconds": round((datetime.now(timezone.utc) - started).total_seconds(), 3),
                "phases": phases,
            }
            audit({"event": "engine_build_timed_out", "phase": phase, "suite": request.suite})
            return {
                "status": "failed", "suite": request.suite, "exit_code": 124,
                "stdout": "\n".join(combined_stdout)[-20000:],
                "stderr": "\n".join(combined_stderr)[-20000:],
                "build": build_result, "test_summary": None,
            }
        combined_stdout.append(f"[{phase}]\n{completed.stdout[-20000:]}")
        combined_stderr.append(f"[{phase}]\n{completed.stderr[-20000:]}")
        phases.append({
            "phase": phase, "status": "passed" if completed.returncode == 0 else "failed",
            "exit_code": completed.returncode,
            "duration_seconds": round((datetime.now(timezone.utc) - phase_started).total_seconds(), 3),
        })
        if completed.returncode != 0:
            build_result = {
                "status": "failed", "phase": phase, "exit_code": completed.returncode,
                "duration_seconds": round((datetime.now(timezone.utc) - started).total_seconds(), 3),
                "phases": phases,
            }
            audit({
                "event": "engine_build_failed", "phase": phase, "suite": request.suite,
                "exit_code": completed.returncode,
            })
            return {
                "status": "failed", "suite": request.suite, "exit_code": completed.returncode,
                "stdout": "\n".join(combined_stdout)[-20000:],
                "stderr": "\n".join(combined_stderr)[-20000:],
                "build": build_result, "test_summary": None,
            }

    build_result = {
        "status": "passed",
        "duration_seconds": round((datetime.now(timezone.utc) - started).total_seconds(), 3),
        "phases": phases,
    }
    audit({"event": "engine_build_completed", "suite": request.suite, "status": "passed"})
    test_result = run_allowlisted_tests(request)
    test_result["build"] = build_result
    return test_result


@app.post("/api/tests/build-and-run")
def build_and_run_tests(request: TestRunRequest):
    """Run the fixed CMake configure/build pipeline followed by an allowlisted CTest suite."""
    return run_engine_build_and_tests(request)


@app.post("/api/tests/build-check")
def build_and_diagnose_tests(request: TestRunRequest):
    """Configure, build, test, and automatically diagnose any build or test failure."""
    result = run_engine_build_and_tests(request)
    if result["status"] == "passed":
        return {"test_run": result, "diagnosis": None}

    try:
        diagnosis = diagnose_test_result(
            result["suite"], result["exit_code"],
            structured_test_output(result), result.get("stderr", ""),
        )
    except ProviderError as exc:
        diagnosis = {
            "status": "unavailable",
            "message": str(exc),
            "needs_human_review": True,
        }

    audit({
        "event": "build_tests_diagnosed",
        "suite": result["suite"],
        "status": result["status"],
        "failed_phase": result.get("build", {}).get("phase"),
        "diagnosis_available": diagnosis.get("status") != "unavailable",
    })
    return {"test_run": result, "diagnosis": diagnosis}


@app.post("/api/tests/diagnose")
def diagnose_test_run(request: TestDiagnosisRequest):
    """Analyze captured test output. This endpoint never edits files or runs commands."""
    try:
        diagnosis = diagnose_test_result(
            request.suite, request.exit_code, request.stdout, request.stderr
        )
    except ProviderError as exc:
        raise HTTPException(status_code=503, detail=str(exc)) from exc

    required = {"summary", "likely_causes", "next_steps", "needs_human_review"}
    if (
        not isinstance(diagnosis, dict)
        or set(diagnosis) != required
        or not isinstance(diagnosis["summary"], str)
        or not isinstance(diagnosis["likely_causes"], list)
        or not all(isinstance(item, str) for item in diagnosis["likely_causes"])
        or not isinstance(diagnosis["next_steps"], list)
        or not all(isinstance(item, str) for item in diagnosis["next_steps"])
        or not isinstance(diagnosis["needs_human_review"], bool)
    ):
        raise HTTPException(status_code=502, detail="AI provider returned an invalid diagnosis")

    audit({
        "event": "tests_diagnosed",
        "suite": request.suite,
        "exit_code": request.exit_code,
        "needs_human_review": diagnosis["needs_human_review"],
    })
    return {"suite": request.suite, "exit_code": request.exit_code, "diagnosis": diagnosis}


@app.post("/api/tests/check")
def run_and_diagnose_tests(request: TestRunRequest):
    """Run an allowlisted suite and automatically ask the AI to explain failures."""
    result = run_allowlisted_tests(request)
    if result["status"] == "passed":
        return {"test_run": result, "diagnosis": None}

    try:
        diagnosis = diagnose_test_result(
            result["suite"], result["exit_code"], structured_test_output(result), result["stderr"]
        )
    except ProviderError as exc:
        diagnosis = {
            "status": "unavailable",
            "message": str(exc),
            "needs_human_review": True,
        }

    audit({
        "event": "tests_checked",
        "suite": result["suite"],
        "status": result["status"],
        "diagnosis_available": diagnosis.get("status") != "unavailable",
    })
    return {"test_run": result, "diagnosis": diagnosis}

@app.post("/api/tasks", status_code=202)
def create_task(request: TaskRequest):
    root = resolve_project_root(request.project_root) if request.project_root else project_path(request.project)
    if not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    task_id = f"task-{uuid4().hex}"
    now = datetime.now(timezone.utc).isoformat()
    task = {
        "task_id": task_id,
        "project": request.project,
        "project_root": str(root),
        "instruction": request.instruction.strip(),
        "status": "queued",
        "created_at": now,
        "updated_at": now,
        "plan": [],
        "provider": None,
        "note": "Queued for the planner. No model or file execution has run yet."
    }
    TASKS.mkdir(parents=True, exist_ok=True)
    task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
    audit({"event": "task_queued", "task_id": task_id, "project": request.project})
    return task

def editor_handoff_state(project_root: Path) -> str:
    """Describe the native editor handoff without treating a missing receipt as success."""
    try:
        resolved_root = project_root.resolve(strict=True)
        ai_directory = (resolved_root / ".aige" / "ai").resolve(strict=True)
    except OSError:
        return "handoff_missing"
    if resolved_root not in ai_directory.parents:
        return "handoff_unavailable"

    processing = ai_directory / "approved.plan.processing"
    rejected = ai_directory / "approved.plan.rejected"
    approved = ai_directory / "approved.plan"
    if processing.is_file():
        # The editor uses this marker while applying. After a crash it is also
        # retained deliberately; the API cannot safely distinguish those cases.
        return "processing_or_interrupted"
    if rejected.is_file():
        return "rejected"
    if approved.is_file():
        return "waiting_for_editor"
    return "handoff_missing"


@app.get("/api/tasks/{task_id}")
def get_task(task_id: str):
    task = read_task(task_id)
    if task.get("status") == "approved":
        root = task_project_root(task)
        task["handoff_state"] = editor_handoff_state(root)
        staged = task.get("staged_batch_state")
        if isinstance(staged, dict):
            batches = staged.get("batches")
            current_index = staged.get("current_batch_index")
            digest = staged.get("batch_digests", {}).get(str(current_index))
            if (isinstance(batches, list) and type(current_index) is int
                    and 1 <= current_index <= len(batches) and isinstance(digest, str)):
                try:
                    from .batch_handoff import verify_completed_batch
                    previous = batches[current_index - 1]
                    verification = verify_completed_batch(
                        root / ".aige" / "ai",
                        task_id=task_id,
                        batch_id=staged.get("batch_id"),
                        batch_index=current_index,
                        batch_count=len(batches),
                        action_count=previous.get("action_count"),
                        content_sha256=digest,
                    )
                except (KeyError, TypeError, ValueError):
                    verification = {"verified": False, "reason": "invalid_staged_batch_state"}
                task["staged_batch_verification"] = verification
                if verification.get("verified"):
                    if current_index == len(batches):
                        now = datetime.now(timezone.utc).isoformat()
                        task["status"] = "applied"
                        if task.get("repair_proposal_status") == "approved":
                            task["repair_proposal_status"] = "applied"
                            history = task.get("repair_history", [])
                            if isinstance(history, list) and history and isinstance(history[-1], dict):
                                history[-1]["status"] = "applied"
                                history[-1]["applied_at"] = now
                        task["handoff_state"] = "applied"
                        task["applied_at"] = now
                        task["updated_at"] = now
                        task["applied_action_count"] = sum(
                            batch.get("action_count", 0) for batch in batches
                            if isinstance(batch, dict)
                        )
                        task["note"] = "AIGE confirmed that every approved staged batch was applied to the project scene."
                        task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
                        audit({"event": "staged_plan_applied", "task_id": task_id,
                               "batch_count": len(batches),
                               "action_count": task["applied_action_count"]})
                    else:
                        task["handoff_state"] = "batch_applied_waiting_approval"
                return public_task_view(task)
        published = task.get("published_batch")
        if isinstance(published, dict) and not isinstance(task.get("staged_batch_state"), dict):
            try:
                from .batch_handoff import verify_completed_batch
                verification = verify_completed_batch(
                    root / ".aige" / "ai",
                    task_id=task_id,
                    batch_id=published.get("batch_id"),
                    batch_index=published.get("batch_index"),
                    batch_count=published.get("batch_count"),
                    action_count=published.get("action_count"),
                    content_sha256=published.get("content_sha256"),
                )
            except (KeyError, TypeError, ValueError):
                verification = {"verified": False, "reason": "invalid_published_batch_state"}
            task["staged_batch_verification"] = verification
            if verification.get("verified"):
                now = datetime.now(timezone.utc).isoformat()
                applied_count = published["action_count"]
                task["status"] = "applied"
                if task.get("repair_proposal_status") == "approved":
                    task["repair_proposal_status"] = "applied"
                    history = task.get("repair_history", [])
                    if isinstance(history, list) and history and isinstance(history[-1], dict):
                        history[-1]["status"] = "applied"
                        history[-1]["applied_at"] = now
                task["handoff_state"] = "applied"
                task["applied_at"] = now
                task["updated_at"] = now
                task["applied_action_count"] = applied_count
                task["note"] = "AIGE confirmed that the approved V2 batch was applied to the project scene."
                task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
                audit({"event": "plan_applied", "task_id": task_id, "action_count": applied_count})
            return task
        result_path = root / ".aige" / "ai" / "last_result.txt"
        try:
            resolved_result = result_path.resolve(strict=True)
            if root not in resolved_result.parents or not resolved_result.is_file():
                return task
            lines = resolved_result.read_text(encoding="utf-8").splitlines()
        except (OSError, UnicodeError, ValueError):
            return task
        if len(lines) != 4 or lines[0] != "AIGE_RESULT_V1" or lines[1] != task_id or lines[2] != "applied":
            return task
        try:
            applied_count = int(lines[3])
        except ValueError:
            return task
        if not 1 <= applied_count <= 100 or applied_count != task.get("editor_action_count"):
            return task
        now = datetime.now(timezone.utc).isoformat()
        task["status"] = "applied"
        if task.get("repair_proposal_status") == "approved":
            task["repair_proposal_status"] = "applied"
            history = task.get("repair_history", [])
            if isinstance(history, list) and history and isinstance(history[-1], dict):
                history[-1]["status"] = "applied"
                history[-1]["applied_at"] = now
        task["handoff_state"] = "applied"
        task["applied_at"] = now
        task["updated_at"] = now
        task["applied_action_count"] = applied_count
        task["note"] = "AIGE confirmed that the approved actions were applied to the project scene."
        task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
        audit({"event": "plan_applied", "task_id": task_id, "action_count": applied_count})
    return task

def _generated_project_report_errors(report: dict) -> list[str]:
    """Reject success-shaped runner output that omits required playable-runtime evidence."""
    errors = []
    if report.get("status") != "passed":
        errors.append("runner_status_not_passed")
    if report.get("project_under_test") is not True:
        errors.append("project_under_test_not_confirmed")

    for field in ("project", "scene"):
        value = report.get(field)
        if not isinstance(value, str) or not value.strip():
            errors.append(f"invalid_or_missing_{field}")

    required_counts = {
        "entity_count": 1,
        "script_count": 1,
        "mesh_assets_verified": 1,
        "physics_body_count": 1,
        "primary_camera_count": 1,
        "camera_script_count": 1,
        "directional_light_count": 1,
        "frames_executed": 120,
    }
    for field, minimum in required_counts.items():
        value = report.get(field)
        if type(value) is not int or value < minimum:
            errors.append(f"invalid_or_missing_{field}")

    primary_camera_count = report.get("primary_camera_count")
    if type(primary_camera_count) is int and primary_camera_count != 1:
        errors.append("expected_exactly_one_primary_camera")

    required_metrics = {
        "camera_follow_distance": (1.0, 10.0),
        "camera_position_change": (0.02, None),
        "camera_aim_error": (None, 0.20),
        "movement_w": (0.05, None),
        "movement_s": (0.05, None),
        "movement_a": (0.05, None),
        "movement_d": (0.05, None),
        "player_movement_distance": (0.05, None),
    }
    for field, (minimum, maximum) in required_metrics.items():
        value = report.get(field)
        if (type(value) not in (int, float)
                or (type(value) is float and not math.isfinite(value))):
            errors.append(f"invalid_or_missing_{field}")
            continue
        if minimum is not None and value < minimum:
            errors.append(f"{field}_below_minimum")
        if maximum is not None and value > maximum:
            errors.append(f"{field}_above_maximum")

    required_flags = (
        "player_physics_verified",
        "player_grounded_after_settle",
        "jump_tested",
        "player_movement_tested",
        "wasd_tested",
        "camera_follow_tested",
    )
    for field in required_flags:
        if report.get(field) is not True:
            errors.append(f"{field}_not_confirmed")
    return errors


def run_generated_project_validation(project_root: Path) -> dict:
    """Execute the applied project's own scene and sandboxed Lua scripts in the headless runtime."""
    executable_name = "aige_project_validation_runner.exe" if os.name == "nt" else "aige_project_validation_runner"
    candidates = [
        TEST_BUILD_DIR / "Release" / executable_name,
        TEST_BUILD_DIR / executable_name,
        TEST_BUILD_DIR / "Debug" / executable_name,
    ]
    runner = next((candidate for candidate in candidates if candidate.is_file()), None)
    if runner is None:
        return {
            "status": "unavailable",
            "exit_code": 127,
            "project_under_test": False,
            "stdout": "",
            "stderr": "Headless project validation runner was not produced by the engine build.",
        }

    try:
        completed = subprocess.run(
            [str(runner), str(project_root), "120"],
            cwd=str(TEST_BUILD_DIR),
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=120,
            check=False,
            shell=False,
        )
    except subprocess.TimeoutExpired as exc:
        stdout = exc.stdout or ""
        stderr = exc.stderr or ""
        if isinstance(stdout, bytes):
            stdout = stdout.decode("utf-8", errors="replace")
        if isinstance(stderr, bytes):
            stderr = stderr.decode("utf-8", errors="replace")
        return {
            "status": "timeout",
            "exit_code": 124,
            "project_under_test": True,
            "stdout": stdout[-20000:],
            "stderr": stderr[-20000:],
        }

    try:
        report = json.loads(completed.stdout.strip().splitlines()[-1])
        if not isinstance(report, dict):
            raise ValueError("Runner report must be a JSON object.")
    except (IndexError, json.JSONDecodeError, ValueError):
        report = {"status": "failed", "error": "Runner did not return a valid JSON report."}

    contract_errors = _generated_project_report_errors(report)
    passed = completed.returncode == 0 and not contract_errors
    return {
        "status": "passed" if passed else "failed",
        "exit_code": completed.returncode if completed.returncode != 0 else (0 if passed else 1),
        "runner_exit_code": completed.returncode,
        "project_under_test": True,
        "report": report,
        "contract_errors": contract_errors,
        "stdout": completed.stdout[-20000:],
        "stderr": completed.stderr[-20000:],
    }


@app.post("/api/tasks/{task_id}/validate")
def validate_applied_task(task_id: str):
    """Build and run gameplay checks for an applied AI task, then persist the result."""
    task = read_task(task_id)
    if task.get("status") != "applied":
        raise HTTPException(
            status_code=409,
            detail="Only tasks confirmed as applied by the editor can be validated.",
        )

    root = task_project_root(task)
    request = TestRunRequest(suite="gameplay", project_root=str(root))
    result = run_engine_build_and_tests(request)
    project_validation = None
    if result.get("status") == "passed":
        project_validation = run_generated_project_validation(root)
        result["project_validation"] = project_validation
        if project_validation["status"] != "passed":
            result["status"] = "failed"
            result["exit_code"] = project_validation.get("exit_code", 1)
            result["stdout"] = (
                result.get("stdout", "") + "\n[generated project execution]\n"
                + project_validation.get("stdout", "")
            )[-20000:]
            result["stderr"] = (
                result.get("stderr", "") + "\n[generated project execution]\n"
                + project_validation.get("stderr", "")
            )[-20000:]
    diagnosis = None
    if result.get("status") != "passed":
        try:
            diagnosis = diagnose_test_result(
                result.get("suite", "gameplay"),
                result.get("exit_code", 1),
                structured_test_output(result),
                result.get("stderr", ""),
            )
        except ProviderError as exc:
            diagnosis = {
                "status": "unavailable",
                "message": str(exc),
                "needs_human_review": True,
            }

    validation = {
        "status": result.get("status", "failed"),
        "suite": "gameplay",
        "scope": (
            "engine_and_generated_project"
            if isinstance(project_validation, dict) and project_validation.get("project_under_test")
            else "engine_gameplay_smoke"
        ),
        "project_under_test": bool(
            isinstance(project_validation, dict) and project_validation.get("project_under_test")
        ),
        "scope_note": (
            "Runs AIGE's allowlisted gameplay CTest targets, then opens the applied project's "
            "default scene in the headless runtime, initializes its project-local assets and "
            "Lua scripts, and executes 120 bounded frames. Lua filesystem, operating-system, "
            "and package-loading libraries are disabled. No graphical editor or GPU rendering "
            "is launched."
            if isinstance(project_validation, dict) and project_validation.get("project_under_test")
            else "Only AIGE's preconfigured headless engine gameplay CTest targets ran; the generated project was not executed."
        ),
        "validated_at": datetime.now(timezone.utc).isoformat(),
        "test_run": result,
        "diagnosis": diagnosis,
    }
    task["validation"] = validation
    if task.get("repair_proposal_status") == "applied":
        task["repair_proposal_status"] = "validated"
        task["repair_validation_status"] = validation["status"]
        history = task.get("repair_history", [])
        if isinstance(history, list) and history and isinstance(history[-1], dict):
            history[-1]["status"] = "validated"
            history[-1]["validated_at"] = validation["validated_at"]
            history[-1]["validation_status"] = validation["status"]
    task["updated_at"] = validation["validated_at"]
    task_path(task_id).write_text(
        json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    audit({
        "event": "applied_task_validated",
        "task_id": task_id,
        "status": validation["status"],
        "diagnosis_available": isinstance(diagnosis, dict)
            and diagnosis.get("status") != "unavailable",
    })
    return {"task": task, "validation": validation}


@app.post("/api/tasks/{task_id}/plan")
def propose_plan(task_id: str, request: PlanRequest):
    task = read_task(task_id)
    # Expand a high-level environment request deterministically before the usual
    # prefab/composite validation. Every generated object remains editable.
    source_actions = []
    for source_action in request.actions:
        if source_action.type == "create_settlement":
            if (not source_action.name or not re.fullmatch(r"[A-Za-z0-9_-]{1,32}", source_action.name)
                    or source_action.position is None or len(source_action.position) != 3
                    or any(not math.isfinite(value) or abs(value) > 100000 for value in source_action.position)):
                raise HTTPException(status_code=422, detail="create_settlement requires a safe name and a bounded 3D position")
            try:
                generated = build_settlement_prefabs(
                    source_action.settlement_type or "", source_action.name,
                    source_action.position,
                    source_action.settlement_seed if source_action.settlement_seed is not None else 1337,
                    source_action.terrain_entity_id,
                )
            except ValueError as exc:
                raise HTTPException(status_code=422, detail=str(exc)) from exc
            source_actions.extend(PlannedAction.model_validate(item) for item in generated)
            continue
        if source_action.type != "create_environment":
            source_actions.append(source_action)
            continue
        if (not source_action.name or not re.fullmatch(r"[A-Za-z0-9_-]{1,32}", source_action.name)
                or source_action.position is None or len(source_action.position) != 3
                or any(not math.isfinite(value) or abs(value) > 100000 for value in source_action.position)):
            raise HTTPException(status_code=422, detail="create_environment requires a safe name and a bounded 3D position")
        try:
            generated = build_environment_prefabs(
                source_action.environment_type or "", source_action.name,
                source_action.position, source_action.environment_radius or 20.0,
                source_action.environment_density or 12,
                source_action.environment_seed if source_action.environment_seed is not None else 1337,
                source_action.terrain_entity_id,
            )
        except ValueError as exc:
            raise HTTPException(status_code=422, detail=str(exc)) from exc
        source_actions.extend(PlannedAction.model_validate(item) for item in generated)
    if len(source_actions) > 1000:
        raise HTTPException(status_code=422, detail="Expanded environment exceeds the 1000-action planning limit")
    validated = []
    normalized_actions = []
    composite_colliders = []
    collider_size_warnings = []
    primitive_collider_warnings = []
    path_parts = []
    placement_reports = []

    # Every entity created by one plan must have a unique name. Composite parts
    # become ordinary scene entities named "<composite>_<part>", so validate
    # those names against both other composites and standalone create_entity actions.
    planned_entity_names = set()
    for action in source_actions:
        candidate_names = []
        if action.type == "create_entity" and action.name:
            candidate_names.append(action.name)
        elif action.type == "create_composite" and action.name and action.parts:
            candidate_names.extend(f"{action.name}_{part.name}" for part in action.parts)
        elif action.type == "create_prefab" and action.name and action.prefab_type:
            try:
                candidate_names.extend(f"{action.name}_{part['name']}" for part in build_prefab_parts(action.prefab_type, action.scale))
            except ValueError as exc:
                raise HTTPException(status_code=422, detail=str(exc)) from exc
        for candidate in candidate_names:
            normalized_name = candidate.casefold()
            if normalized_name in planned_entity_names:
                raise HTTPException(
                    status_code=422,
                    detail=f"Plan contains duplicate entity name: {candidate}",
                )
            planned_entity_names.add(normalized_name)

    for action in source_actions:
        if action.type == "create_prefab":
            if not action.name or not re.fullmatch(r"[A-Za-z0-9_-]{1,32}", action.name):
                raise HTTPException(status_code=422, detail="create_prefab requires a safe name")
            try:
                parts = [CompositePart.model_validate(part)
                         for part in build_prefab_parts(action.prefab_type or "", action.scale)]
            except ValueError as exc:
                raise HTTPException(status_code=422, detail=str(exc)) from exc
            action = action.model_copy(update={"type": "create_composite", "parts": parts, "scale": None, "prefab_type": None})
        if action.type != "create_composite":
            normalized_actions.append(action)
            continue
        if (not action.name or not re.fullmatch(r"[A-Za-z0-9_-]{1,32}", action.name)
                or not action.parts or not 1 <= len(action.parts) <= 20):
            raise HTTPException(status_code=422, detail="create_composite requires a safe name and 1 to 20 parts")
        base = list(action.position or [0.0, 0.0, 0.0])
        if action.auto_place is True:
            if not action.parts:
                raise HTTPException(status_code=422, detail={"code": "auto_placement_configuration_required", "message": "Composite auto-placement requires at least one part."})
            # Validate geometry before deriving bounds or invoking the solver. This
            # keeps malformed vectors from producing misleading placement results.
            for part in action.parts:
                if (len(part.position) != 3 or len(part.scale) != 3
                        or any(not math.isfinite(value) or abs(value) > 100000 for value in part.position)
                        or any(not math.isfinite(value) or not 0.001 <= value <= 10000 for value in part.scale)):
                    raise HTTPException(status_code=422, detail="Composite part transform, collider size, or material is outside supported ranges")
            min_x = min(part.position[0] - abs(part.scale[0]) * 0.5 for part in action.parts)
            max_x = max(part.position[0] + abs(part.scale[0]) * 0.5 for part in action.parts)
            min_y = min(part.position[1] - abs(part.scale[1]) * 0.5 for part in action.parts)
            max_y = max(part.position[1] + abs(part.scale[1]) * 0.5 for part in action.parts)
            min_z = min(part.position[2] - abs(part.scale[2]) * 0.5 for part in action.parts)
            max_z = max(part.position[2] + abs(part.scale[2]) * 0.5 for part in action.parts)
            center_offset = [(min_x + max_x) * 0.5, (min_y + max_y) * 0.5, (min_z + max_z) * 0.5]
            derived_footprint = [(max_x - min_x) * 0.5, (max_z - min_z) * 0.5]
            if action.placement_footprint_half_extents is not None:
                override = action.placement_footprint_half_extents
                if len(override) != 2 or any(not math.isfinite(value) or value < 0 for value in override):
                    raise HTTPException(status_code=422, detail={"code": "invalid_auto_placement_configuration", "message": "placement_footprint_half_extents must contain two finite non-negative values."})
                footprint = [max(derived_footprint[i], override[i]) for i in range(2)]
            else:
                footprint = derived_footprint
            derived_half_height = (max_y - min_y) * 0.5
            half_height = max(derived_half_height, action.placement_half_height or 0.0)
            requested_center = [base[i] + center_offset[i] for i in range(3)]
            try:
                placement = solve_construction_placement(
                    requested_center, footprint,
                    list(request.existing_static_colliders) + list(composite_colliders),
                    half_height=half_height,
                    clearance=action.placement_clearance if action.placement_clearance is not None else 0.15,
                    search_radius=action.placement_search_radius if action.placement_search_radius is not None else 8.0,
                    grid_step=action.placement_grid_step if action.placement_grid_step is not None else 1.0,
                    candidate_budget=action.placement_candidate_budget if action.placement_candidate_budget is not None else 256,
                )
            except (TypeError, ValueError) as exc:
                raise HTTPException(status_code=422, detail={"code": "invalid_auto_placement_configuration", "message": str(exc)}) from exc
            if placement["status"] != "placed":
                raise HTTPException(status_code=422, detail={"code": placement.get("failure_code", "no_valid_position"), "entity_id": action.name, "candidates_checked": placement.get("candidates_checked", 0), "failure_counts": placement.get("failure_counts", {})})
            placement_reports.append({
                "entity_id": action.name,
                "requested_position": requested_center,
                "position": placement["position"],
                "offset": placement["offset"],
                "candidates_checked": placement["candidates_checked"],
                "failure_counts": placement["failure_counts"],
                "scope": ("existing scene and current-plan static colliders"
                          if request.scene_obstacle_context_complete else
                          "available existing scene and current-plan static colliders; scene context was truncated"),
            })
            base = [placement["position"][i] - center_offset[i] for i in range(3)]
        if len(base) != 3 or any(not math.isfinite(v) or abs(v) > 100000 for v in base):
            raise HTTPException(status_code=422, detail="Composite origin must contain 3 bounded finite numbers")
        part_names = [part.name.casefold() for part in action.parts]
        if len(set(part_names)) != len(part_names):
            raise HTTPException(status_code=422, detail="Composite part names must be unique")
        for part in action.parts:
            vectors = (part.position, part.rotation, part.scale, part.base_color)
            if any(len(vector) != 3 or any(not math.isfinite(v) for v in vector) for vector in vectors):
                raise HTTPException(status_code=422, detail="Composite vectors must contain 3 finite numbers")
            world_position = [base[index] + part.position[index] for index in range(3)]
            if any(token in action.name.casefold() for token in ("path", "trail", "road", "track")):
                path_parts.append({
                    "entity_id": f"{action.name}_{part.name}",
                    "position": world_position,
                    "half_extents": [value * 0.5 for value in part.scale],
                })
            if (any(abs(v) > 100000 for v in part.position + part.rotation)
                    or any(not math.isfinite(v) or abs(v) > 100000 for v in world_position)
                    or any(not 0.001 <= v <= 10000 for v in part.scale)
                    or (part.collision and any(v > 2000.0 for v in part.scale))
                    or any(not 0.0 <= v <= 1.0 for v in part.base_color)
                    or not 0.04 <= part.roughness <= 1.0
                    or not 0.0 <= part.metallic <= 1.0):
                raise HTTPException(status_code=422, detail="Composite part transform, collider size, or material is outside supported ranges")
            entity_name = f"{action.name}_{part.name}"
            if len(entity_name) > 80:
                raise HTTPException(status_code=422, detail="Composite part entity name is too long")
            normalized_actions.extend([
                PlannedAction(type="create_entity", name=entity_name),
                PlannedAction(type="create_primitive", entity_id=entity_name, primitive=part.primitive),
                PlannedAction(type="set_transform", entity_id=entity_name, position=world_position,
                              rotation=part.rotation, scale=part.scale,
                              terrain_entity_id=action.terrain_entity_id),
                PlannedAction(type="set_material", entity_id=entity_name, base_color=part.base_color,
                              roughness=part.roughness, metallic=part.metallic),
            ])
            if part.collision:
                # Composite collision is deliberately static and bounded. Use the part's
                # primitive dimensions as a box collider; thin dimensions get a safe minimum.
                half_extents = [max(0.05, value * 0.5) for value in part.scale]
                inflated_axes = [
                    axis for axis, value in enumerate(part.scale) if value * 0.5 < 0.05
                ]
                if inflated_axes:
                    axis_names = ["X", "Y", "Z"]
                    collider_size_warnings.append({
                        "code": "composite_collider_minimum_inflation",
                        "entities": [entity_name],
                        "axes": [axis_names[axis] for axis in inflated_axes],
                        "visual_half_extents": [round(part.scale[axis] * 0.5, 4) for axis in inflated_axes],
                        "collider_half_extent": 0.05,
                        "message": (
                            f"Collider for {entity_name} is larger than its visual part on "
                            f"{', '.join(axis_names[axis] for axis in inflated_axes)} because "
                            "the engine enforces a 0.05 minimum half-extent."
                        ),
                        "approximation": "Visual half-extents are derived from primitive scale; rotation is not included.",
                    })
                if part.primitive in {"sphere", "cylinder", "cone"}:
                    primitive_collider_warnings.append({
                        "code": "composite_primitive_box_collider_approximation",
                        "entities": [entity_name],
                        "primitive": part.primitive,
                        "message": (
                            f"{part.primitive.title()} part {entity_name} uses a box collider; "
                            "the collider can occupy space outside the curved visual surface."
                        ),
                        "approximation": "Static collision uses an axis-aligned box; curved primitive geometry is not represented.",
                    })
                normalized_actions.append(PlannedAction(
                    type="set_physics", entity_id=entity_name, half_extents=half_extents,
                    mass=1.0, restitution=0.0, use_gravity=False, is_static=True,
                ))
                composite_colliders.append({
                    "entity_id": entity_name,
                    "position": world_position,
                    "half_extents": half_extents,
                })
    try:
        validate_plan_reference_order(normalized_actions)
    except ValueError as exc:
        raise HTTPException(status_code=422, detail=str(exc)) from exc

    # Build a deterministic placement obstacle set from static colliders in this plan.
    # Composite colliders are already in world space; standalone physics uses its paired transform.
    planned_colliders = list(request.existing_static_colliders) + list(composite_colliders)
    known_collider_ids = {item["entity_id"] for item in planned_colliders}
    transforms_by_entity = {
        action.entity_id: action.position
        for action in normalized_actions
        if action.type == "set_transform" and action.entity_id and action.position is not None
    }
    for physics_action in normalized_actions:
        if (physics_action.type != "set_physics" or physics_action.is_static is not True
                or not physics_action.entity_id or physics_action.entity_id in known_collider_ids
                or physics_action.half_extents is None):
            continue
        collider_position = transforms_by_entity.get(physics_action.entity_id)
        if collider_position is None:
            continue
        planned_colliders.append({
            "entity_id": physics_action.entity_id,
            "position": collider_position,
            "half_extents": physics_action.half_extents,
            "is_static": True,
        })
        known_collider_ids.add(physics_action.entity_id)

    for placement_action in normalized_actions:
        if placement_action.type != "set_transform" or placement_action.auto_place is not True:
            continue
        if (not placement_action.entity_id or placement_action.position is None
                or placement_action.placement_footprint_half_extents is None):
            raise HTTPException(
                status_code=422,
                detail={"code": "auto_placement_configuration_required",
                        "message": "auto_place requires entity_id, position, and placement_footprint_half_extents."},
            )
        requested_position = list(placement_action.position)
        try:
            result = solve_construction_placement(
                requested_position,
                placement_action.placement_footprint_half_extents,
                [item for item in planned_colliders
                 if item.get("entity_id") != placement_action.entity_id],
                half_height=placement_action.placement_half_height if placement_action.placement_half_height is not None else 0.5,
                clearance=placement_action.placement_clearance if placement_action.placement_clearance is not None else 0.15,
                search_radius=placement_action.placement_search_radius if placement_action.placement_search_radius is not None else 8.0,
                grid_step=placement_action.placement_grid_step if placement_action.placement_grid_step is not None else 1.0,
                candidate_budget=placement_action.placement_candidate_budget if placement_action.placement_candidate_budget is not None else 256,
            )
        except (TypeError, ValueError) as exc:
            raise HTTPException(
                status_code=422,
                detail={"code": "invalid_auto_placement_configuration", "message": str(exc)},
            ) from exc
        if result["status"] != "placed":
            raise HTTPException(
                status_code=422,
                detail={"code": result.get("failure_code", "no_valid_position"),
                        "entity_id": placement_action.entity_id,
                        "candidates_checked": result.get("candidates_checked", 0),
                        "failure_counts": result.get("failure_counts", {})},
            )
        placement_action.position = result["position"]
        placement_reports.append({
            "entity_id": placement_action.entity_id,
            "requested_position": requested_position,
            "position": result["position"],
            "offset": result["offset"],
            "candidates_checked": result["candidates_checked"],
            "failure_counts": result["failure_counts"],
            "scope": ("existing scene and current-plan static colliders"
                      if request.scene_obstacle_context_complete else
                      "available existing scene and current-plan static colliders; scene context was truncated"),
        })

    if len(normalized_actions) > 1000:
        raise HTTPException(status_code=422, detail="Expanded plan cannot contain more than 1000 planning actions")
    for action in normalized_actions:
        item = action.model_dump(exclude_none=True)
        if action.type in {"create_scene", "create_entity"} and not action.name:
            raise HTTPException(status_code=422, detail=f"{action.type} requires name")
        if action.type == "create_primitive":
            if not action.entity_id or action.primitive not in {"cube", "plane", "sphere", "cylinder", "cone"}:
                raise HTTPException(status_code=422, detail="create_primitive requires entity_id and an allowlisted primitive")
        if action.type == "set_transform":
            if not action.entity_id or (action.position is None and action.rotation is None and action.scale is None):
                raise HTTPException(status_code=422, detail="set_transform requires entity_id and a transform")
            for vector in (action.position, action.rotation, action.scale):
                if vector is not None and (len(vector) != 3 or any(abs(v) > 100000 for v in vector)):
                    raise HTTPException(status_code=422, detail="Transform vectors must contain 3 bounded numbers")
        if action.type == "set_physics":
            extents = action.half_extents
            if (not action.entity_id or extents is None or len(extents) != 3 or
                    action.mass is None or action.restitution is None or
                    action.use_gravity is None or action.is_static is None):
                raise HTTPException(status_code=422, detail="set_physics requires entity_id, half_extents, mass, restitution, use_gravity, and is_static")
            if (any(not 0.05 <= value <= 1000.0 for value in extents) or
                    not 0.05 <= action.mass <= 10000.0 or
                    not 0.0 <= action.restitution <= 1.0):
                raise HTTPException(status_code=422, detail="Physics values are outside supported ranges")
        if action.type == "set_camera":
            if (not action.entity_id or action.fov_degrees is None or
                    action.near_plane is None or action.far_plane is None or
                    action.primary is None):
                raise HTTPException(status_code=422, detail="set_camera requires entity_id, fov_degrees, near_plane, far_plane, and primary")
            if (not 1.0 <= action.fov_degrees <= 179.0 or
                    not 0.001 <= action.near_plane <= 999999.0 or
                    not action.near_plane < action.far_plane <= 100000.0):
                raise HTTPException(status_code=422, detail="Camera values are outside supported ranges")
        if action.type == "set_interactable":
            prompt = action.interaction_prompt
            distance = action.interaction_max_distance
            if (not action.entity_id or action.interactable_enabled is None or
                    not isinstance(prompt, str) or not prompt.strip() or
                    any(ch in prompt for ch in "\r\n\t") or distance is None):
                raise HTTPException(status_code=422, detail="set_interactable requires entity_id, interactable_enabled, interaction_prompt, and interaction_max_distance")
            if not 0.0 < distance <= 1000.0:
                raise HTTPException(status_code=422, detail="Interaction distance must be greater than 0 and at most 1000")
        if action.type == "set_health":
            if (not action.entity_id or action.health_current is None or
                    action.health_maximum is None or action.health_current > action.health_maximum):
                raise HTTPException(status_code=422, detail="set_health requires entity_id, health_current, and health_maximum with current not above maximum")
        if action.type == "set_directional_light":
            color = action.light_color
            if not action.entity_id or color is None or len(color) != 3 or action.intensity is None:
                raise HTTPException(status_code=422, detail="set_directional_light requires entity_id, RGB light_color, and intensity")
            if (any(not 0.0 <= value <= 1.0 for value in color) or
                    not 0.0 <= action.intensity <= 100.0):
                raise HTTPException(status_code=422, detail="Directional light values are outside supported ranges")
        if action.type == "set_mesh":
            if not action.entity_id or not action.asset_path:
                raise HTTPException(status_code=422, detail="set_mesh requires entity_id and asset_path")
            mesh_path = Path(action.asset_path)
            if mesh_path.is_absolute() or ".." in mesh_path.parts or "." in mesh_path.parts or "\\" in action.asset_path or ":" in action.asset_path or mesh_path.suffix.lower() != ".obj":
                raise HTTPException(status_code=422, detail="Mesh path must be a safe relative .obj path inside Assets")
        if action.type == "set_material":
            if not action.entity_id or action.base_color is None or len(action.base_color) != 3:
                raise HTTPException(status_code=422, detail="set_material requires entity_id and RGB base_color")
            if any(not 0.0 <= v <= 1.0 for v in action.base_color):
                raise HTTPException(status_code=422, detail="Material RGB values must be between 0 and 1")
            if action.roughness is not None and not 0.04 <= action.roughness <= 1.0:
                raise HTTPException(status_code=422, detail="Material roughness must be between 0.04 and 1")
            if action.metallic is not None and not 0.0 <= action.metallic <= 1.0:
                raise HTTPException(status_code=422, detail="Material metallic must be between 0 and 1")
        if action.type == "attach_lua_script":
            if not action.entity_id or not action.script_path:
                raise HTTPException(status_code=422, detail="attach_lua_script requires entity_id and script_path")
            script = Path(action.script_path)
            if script.is_absolute() or ".." in script.parts or script.suffix.lower() != ".lua":
                raise HTTPException(status_code=422, detail="Script path must be a relative .lua path inside the project")
        if action.type == "create_lua_script":
            if not action.entity_id or not action.script_path or not action.script_content:
                raise HTTPException(status_code=422, detail="create_lua_script requires entity_id, script_path, and script_content")
            script = Path(action.script_path)
            if script.is_absolute() or ".." in script.parts or "\\" in action.script_path or ":" in action.script_path or script.suffix.lower() != ".lua":
                raise HTTPException(status_code=422, detail="Generated script path must be a safe relative .lua path inside Assets")
            if chr(0) in action.script_content or not action.script_content.strip():
                raise HTTPException(status_code=422, detail="Generated Lua script must contain non-empty text")
        if action.type == "update_lua_script":
            try:
                validate_lua_script_update(task_project_root(task), action, item)
            except ValueError as exc:
                raise HTTPException(status_code=422, detail=str(exc)) from exc
        validated.append(item)
    task["plan"] = validated
    task["spatial_warnings"] = (
        find_composite_overlap_warnings(composite_colliders)
        + find_path_obstruction_warnings(path_parts, composite_colliders)
        + collider_size_warnings
        + primitive_collider_warnings
        + find_player_spawn_overlap_warnings(normalized_actions)
    )
    task["construction_report"] = build_construction_report(
        validated, task["spatial_warnings"],
        source_actions=[action.model_dump(exclude_none=True) for action in request.actions],
    )
    task["placement_reports"] = placement_reports
    task["provider"] = request.provider
    task["status"] = "planned"
    task["updated_at"] = datetime.now(timezone.utc).isoformat()
    task["note"] = "Validated proposal only. Actions have not been executed."
    TASKS.mkdir(parents=True, exist_ok=True)
    task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
    audit({"event": "plan_proposed", "task_id": task_id, "action_count": len(validated), "provider": request.provider})
    return task


def rank_project_context_candidates(instruction: str, files: list[dict]) -> list[dict]:
    """Rank project files by request relevance while keeping deterministic tie-breaking."""
    stop_words = {
        "a", "as", "ao", "aos", "com", "como", "da", "das", "de", "do",
        "dos", "e", "em", "eu", "fazer", "meu", "minha", "o", "os",
        "para", "por", "que", "um", "uma", "the", "and", "for", "with",
    }
    request_terms = {
        term for term in re.findall(r"[a-z0-9_]+", instruction.lower())
        if len(term) > 2 and term not in stop_words
    }
    category_priority = {"script": 5, "source": 4, "scene": 4, "configuration": 3, "asset": 1}

    def score(item: dict) -> tuple[int, str]:
        path = str(item.get("path", ""))
        category = str(item.get("category", "")).lower()
        content = item.get("content")
        searchable = path.lower()
        if isinstance(content, str):
            searchable += " " + content[:8192].lower()
        file_terms = set(re.findall(r"[a-z0-9_]+", searchable))
        relevance = len(request_terms.intersection(file_terms))
        filename = Path(path).stem.lower()
        if filename and filename in request_terms:
            relevance += 3
        return (category_priority.get(category, 0) + relevance * 6, path.lower())

    return sorted(files, key=lambda item: (-score(item)[0], score(item)[1]))

def build_plan_reference_report(files: list[dict], actions: list[dict]) -> dict:
    """Report whether planned entity and Lua-script references have known targets."""
    project_entities = set()
    existing_scripts = set()
    slash = chr(92)
    def normalize_script_path(value: str) -> str:
        parts = [part for part in value.replace(slash, "/").split("/") if part not in {"", "."}]
        normalized = "/".join(parts).casefold()
        return normalized[7:] if normalized.startswith("assets/") else normalized

    for item in files:
        if not isinstance(item, dict):
            continue
        if item.get("category") == "script" and isinstance(item.get("path"), str):
            existing_scripts.add(normalize_script_path(item["path"]))
        summary = item.get("scene_summary")
        if not isinstance(summary, dict) or not summary.get("valid"):
            continue
        for entity in summary.get("entities", []):
            if isinstance(entity, dict) and isinstance(entity.get("name"), str):
                project_entities.add(entity["name"].casefold())

    planned_entities = set()
    planned_scripts = set()
    for action in actions:
        kind = action.get("type")
        if kind in {"create_entity", "create_terrain"} and isinstance(action.get("name"), str):
            planned_entities.add(action["name"].casefold())
        elif kind == "create_composite" and isinstance(action.get("name"), str):
            for part in action.get("parts", []):
                if isinstance(part, dict) and isinstance(part.get("name"), str):
                    planned_entities.add(f'{action["name"]}_{part["name"]}'.casefold())
        elif kind == "create_scene":
            planned_entities.update({"main camera", "directional light"})
        if kind == "create_lua_script" and isinstance(action.get("script_path"), str):
            planned_scripts.add(normalize_script_path(action["script_path"]))

    entity_references = []
    for index, action in enumerate(actions):
        target = action.get("entity_id")
        if not isinstance(target, str) or action.get("type") in {"create_entity", "create_scene", "create_composite", "create_terrain"}:
            continue
        key = target.casefold()
        status = ("created_in_plan" if key in planned_entities else
                  "confirmed_in_project" if key in project_entities else "unresolved")
        entity_references.append({
            "action_index": index, "action_type": action.get("type"),
            "entity_id": target, "status": status,
        })

    script_references = []
    created_script_paths = set()
    for index, action in enumerate(actions):
        kind = action.get("type")
        path = action.get("script_path")
        if kind not in {"attach_lua_script", "update_lua_script", "create_lua_script"} or not isinstance(path, str):
            continue
        key = normalize_script_path(path)
        if kind == "create_lua_script":
            status = (
                "path_conflict"
                if key in existing_scripts or key in created_script_paths
                else "created_in_plan"
            )
            created_script_paths.add(key)
        else:
            status = ("confirmed_in_project" if key in existing_scripts else
                      "created_in_plan" if key in planned_scripts else "unresolved")
        script_references.append({
            "action_index": index, "action_type": kind,
            "script_path": path, "status": status,
        })

    unresolved = sum(item["status"] == "unresolved" for item in entity_references + script_references)
    conflicts = sum(item["status"] == "path_conflict" for item in script_references)
    return {
        "status": "review_required" if unresolved or conflicts else "references_resolved",
        "entity_reference_count": len(entity_references),
        "script_reference_count": len(script_references),
        "unresolved_count": unresolved,
        "path_conflict_count": conflicts,
        "entity_references": entity_references,
        "script_references": script_references,
        "analysis_mode": "deterministic_project_manifest_and_plan_matching",
        "note": "This report checks names and paths visible in the bounded project scan; unresolved references may still exist in files or scenes outside the inspected context.",
    }


def build_execution_waves(steps: list[dict]) -> list[list[str]]:
    """Return stable topological waves; independent steps share a wave."""
    remaining = {step["id"]: set(step.get("depends_on", [])) for step in steps}
    known = set(remaining)
    if any(not dependencies.issubset(known) for dependencies in remaining.values()):
        raise ValueError("Execution phase references an unknown prerequisite")

    completed = set()
    waves = []
    while len(completed) < len(remaining):
        ready = [
            step["id"] for step in steps
            if step["id"] not in completed
            and remaining[step["id"]].issubset(completed)
        ]
        if not ready:
            raise ValueError("Execution phase dependencies contain a cycle")
        waves.append(ready)
        completed.update(ready)
    return waves


def partition_action_batches(action_count: int, action_dependencies: list[dict],
                             max_actions: int = 100) -> list[list[int]]:
    """Split actions at stable boundaries without separating a proven prerequisite.

    Indices remain in their original order. A cut is forbidden whenever it would
    place an action's prerequisite in an earlier batch and the dependent action
    in a later batch; this keeps each proven dependency-connected range together.
    """
    if (type(action_count) is not int or action_count < 0
            or type(max_actions) is not int or not 1 <= max_actions <= 100):
        raise ValueError("Invalid action count or batch size")

    forbidden_boundaries = set()
    for dependency in action_dependencies:
        if not isinstance(dependency, dict):
            raise ValueError("Invalid action dependency record")
        dependent = dependency.get("action_index")
        prerequisites = dependency.get("depends_on_action_indices")
        if (type(dependent) is not int or not 0 <= dependent < action_count
                or not isinstance(prerequisites, list)):
            raise ValueError("Invalid action dependency indices")
        for prerequisite in prerequisites:
            if (type(prerequisite) is not int or not 0 <= prerequisite < dependent):
                raise ValueError("Action prerequisite must precede its dependent action")
            forbidden_boundaries.update(range(prerequisite + 1, dependent + 1))

    batches = []
    start = 0
    while start < action_count:
        end = min(start + max_actions, action_count)
        while end < action_count and end > start and end in forbidden_boundaries:
            end -= 1
        if end == start:
            raise ValueError(
                "A dependency-connected action range exceeds the 100-action batch limit"
            )
        batches.append(list(range(start, end)))
        start = end
    return batches


def build_execution_plan(actions: list[dict]) -> dict:
    """Group actions into phases and expose only provable action prerequisites."""
    phases = [
        ("scene_setup", "Preparar a cena", "A cena-alvo e seus elementos-base estão definidos."),
        ("world_construction", "Construir o mundo", "Terreno, entidades e estruturas visuais estão preparados."),
        ("entity_configuration", "Configurar entidades e física", "Transformações, materiais, malhas e colisões estão configurados."),
        ("gameplay_scripts", "Adicionar lógica de gameplay", "Scripts Lua foram criados ou vinculados aos objetos corretos."),
        ("presentation", "Configurar câmera e iluminação", "Câmera principal e iluminação estão configuradas."),
    ]
    phase_for_type = {
        "create_scene": "scene_setup",
        "create_terrain": "world_construction", "create_composite": "world_construction",
        "create_entity": "world_construction", "create_primitive": "world_construction",
        "set_transform": "entity_configuration", "set_material": "entity_configuration",
        "set_mesh": "entity_configuration", "set_physics": "entity_configuration", "set_interactable": "entity_configuration",
        "create_lua_script": "gameplay_scripts", "update_lua_script": "gameplay_scripts",
        "attach_lua_script": "gameplay_scripts",
        "set_camera": "presentation", "set_directional_light": "presentation",
    }
    grouped = {key: [] for key, _, _ in phases}
    for index, action in enumerate(actions):
        grouped[phase_for_type.get(action.get("type"), "entity_configuration")].append(index)

    scene_creator = next(
        (index for index, action in enumerate(actions)
         if action.get("type") == "create_scene"), None
    )
    entity_creators = {}
    script_creators = {}
    for index, action in enumerate(actions):
        action_type = action.get("type")
        if action_type in {"create_entity", "create_terrain"}:
            name = action.get("name")
            if isinstance(name, str) and name:
                entity_creators.setdefault(name.casefold(), index)
        elif action_type == "create_composite":
            composite_name = action.get("name")
            parts = action.get("parts", [])
            if isinstance(composite_name, str) and composite_name and isinstance(parts, list):
                for part in parts:
                    if isinstance(part, dict) and isinstance(part.get("name"), str) and part["name"]:
                        entity_name = f"{composite_name}_{part['name']}"
                        entity_creators.setdefault(entity_name.casefold(), index)
        if action_type == "create_lua_script":
            path = action.get("script_path")
            if isinstance(path, str) and path:
                script_creators.setdefault(path, index)

    action_dependencies = []
    for index, action in enumerate(actions):
        prerequisites = []
        reasons = []
        action_type = action.get("type")
        if scene_creator is not None and index != scene_creator and scene_creator < index:
            prerequisites.append(scene_creator)
            reasons.append("target_scene_created")
        target = action.get("entity_id")
        creator = entity_creators.get(target.casefold()) if isinstance(target, str) else None
        if creator is not None and creator < index and creator not in prerequisites:
            prerequisites.append(creator)
            reasons.append("target_entity_created")
        terrain_target = action.get("terrain_entity_id")
        terrain_creator = (
            entity_creators.get(terrain_target.casefold())
            if isinstance(terrain_target, str) else None
        )
        if terrain_creator is not None and terrain_creator < index:
            if terrain_creator not in prerequisites:
                prerequisites.append(terrain_creator)
            reasons.append("target_terrain_created")
        script_path = action.get("script_path")
        script_creator = script_creators.get(script_path) if isinstance(script_path, str) else None
        if action_type == "attach_lua_script" and script_creator is not None and script_creator < index:
            if script_creator not in prerequisites:
                prerequisites.append(script_creator)
            reasons.append("script_created")
        if prerequisites:
            action_dependencies.append({
                "action_index": index,
                "depends_on_action_indices": sorted(prerequisites),
                "reasons": reasons,
            })

    steps = []
    action_to_step = {}
    for phase, title, outcome in phases:
        indices = grouped[phase]
        if not indices:
            continue
        step_id = f"step_{len(steps) + 1}"
        steps.append({
            "id": step_id, "phase": phase, "title": title, "status": "proposed",
            "action_indices": indices, "action_count": len(indices),
            "depends_on": [],
            "expected_outcome": outcome,
        })
        for action_index in indices:
            action_to_step[action_index] = step_id

    # Derive phase gates from the action-level dependency graph. Unrelated
    # phases can proceed independently; only proven cross-phase prerequisites
    # block a phase. This avoids serializing presentation behind Lua work, etc.
    phase_dependencies = {}
    for dependency in action_dependencies:
        dependent_step = action_to_step.get(dependency["action_index"])
        if dependent_step is None:
            continue
        for prerequisite_index in dependency["depends_on_action_indices"]:
            prerequisite_step = action_to_step.get(prerequisite_index)
            if prerequisite_step and prerequisite_step != dependent_step:
                phase_dependencies.setdefault(dependent_step, set()).add(prerequisite_step)

    for step in steps:
        step["depends_on"] = sorted(
            phase_dependencies.get(step["id"], set()),
            key=lambda step_id: next(
                index for index, candidate in enumerate(steps)
                if candidate["id"] == step_id
            ),
        )

    phase_dependency_count = sum(len(step["depends_on"]) for step in steps)
    execution_waves = build_execution_waves(steps)
    action_batches = partition_action_batches(len(actions), action_dependencies)
    batch_preview = {
        "max_actions_per_batch": 100,
        "batch_count": len(action_batches),
        "batches": [
            {"batch_index": index + 1, "action_indices": indices,
             "action_count": len(indices)}
            for index, indices in enumerate(action_batches)
        ],
    }
    return {
        "status": "proposed", "execution_mode": "approval_required",
        "dependency_model": "proven_action_dependencies_dag",
        "action_count": len(actions), "step_count": len(steps), "steps": steps,
        "batch_preview": batch_preview,
        "execution_waves": execution_waves,
        "execution_wave_count": len(execution_waves),
        "action_dependencies": action_dependencies,
        "dependency_count": len(action_dependencies),
        "phase_dependency_count": phase_dependency_count,
        "note": (
            "As etapas preservam uma ordem de apresentação estável, mas não impõem "
            "dependências artificiais entre fases. Uma fase depende de outra somente "
            "quando uma ação sua referencia uma ação criadora na fase anterior. "
            "Fases independentes podem avançar em paralelo após aprovação. Nada foi executado."
        ),
    }

def build_project_context_report(inspected: dict, context: list[dict],
                                  total_bytes: int, relationships: dict) -> dict:
    """Return an auditable summary of the bounded context supplied to the planner."""
    inspected_files = inspected.get("files", [])
    included_paths = [
        item["path"] for item in context
        if isinstance(item, dict) and isinstance(item.get("path"), str)
        and not item["path"].startswith("__aige_")
    ]
    included_set = set(included_paths)
    category_counts = {}
    for item in inspected_files:
        if not isinstance(item, dict):
            continue
        category = item.get("category", "unknown")
        category_counts[category] = category_counts.get(category, 0) + 1
    omitted_paths = [
        item["path"] for item in inspected_files
        if isinstance(item, dict) and isinstance(item.get("path"), str)
        and item["path"] not in included_set
    ]
    return {
        "status": "partial" if inspected.get("truncated") or omitted_paths else "complete",
        "files_discovered": len(inspected_files),
        "files_included": len(included_paths),
        "files_omitted": len(omitted_paths),
        "included_paths": included_paths,
        "category_counts": category_counts,
        "context_bytes": total_bytes,
        "context_byte_limit": 65536,
        "file_limit": 30,
        "project_scan_truncated": bool(inspected.get("truncated", False)),
        "relationships": {
            "nodes": relationships.get("node_count", 0),
            "edges": relationships.get("edge_count", 0),
            "truncated": bool(relationships.get("truncated", False)),
        },
        "scene_summaries": sum(
            1 for item in inspected_files
            if isinstance(item, dict) and isinstance(item.get("scene_summary"), dict)
        ),
    }


@app.post("/api/tasks/{task_id}/generate-plan")
def generate_plan(task_id: str, request: GeneratePlanRequest):
    task = read_task(task_id)
    root = task_project_root(task)
    inspected = inspect_project_files(root)
    add_structured_scene_summaries(inspected["files"])
    context = []
    total_bytes = 0
    capability_context = {
        "path": "__aige_capability_catalog__.json",
        "content": json.dumps(capability_catalog(), ensure_ascii=False),
    }
    capability_context_bytes = len(capability_context["content"].encode("utf-8"))
    # Reserve context space and one slot so the model always receives the
    # same authoritative capability contract used by deterministic coverage.
    context_budget_bytes = 65536 - capability_context_bytes
    candidates = rank_project_context_candidates(
        task["instruction"], inspected["files"]
    )
    for item in candidates:
        content = item.get("content")
        if not isinstance(content, str):
            if item.get("category") != "asset" or "content_omitted" in item:
                continue
            content = (
                "[Binary asset metadata only; file bytes are not included. "
                f"Category: asset. Size: {item['size']} bytes.]"
            )
        encoded_size = len(content.encode("utf-8"))
        if len(context) >= 29 or total_bytes + encoded_size > context_budget_bytes:
            continue
        context.append({"path": item["path"], "content": content})
        total_bytes += encoded_size
    relationships = build_project_relationships(inspected["files"])
    relationship_context = {
        "path": "__aige_project_relationships__.json",
        "content": json.dumps(relationships, ensure_ascii=False),
    }
    if len(context) < 29 and total_bytes + len(relationship_context["content"].encode("utf-8")) <= context_budget_bytes:
        context.append(relationship_context)
        total_bytes += len(relationship_context["content"].encode("utf-8"))
    scene_summaries = [
        {"path": item["path"], "scene": item["scene_summary"]}
        for item in inspected["files"] if isinstance(item.get("scene_summary"), dict)
    ]
    existing_static_colliders = []
    scene_obstacle_context_complete = not inspected.get("truncated", False)
    for scene_item in inspected["files"]:
        summary = scene_item.get("scene_summary")
        if not isinstance(summary, dict) or not summary.get("valid"):
            if scene_item.get("category") == "scene":
                scene_obstacle_context_complete = False
            continue
        if summary.get("entities_truncated"):
            scene_obstacle_context_complete = False
        for entity in summary.get("entities", []):
            physics = entity.get("physics") if isinstance(entity, dict) else None
            transform = entity.get("transform") if isinstance(entity, dict) else None
            if not isinstance(physics, dict) or physics.get("static") is not True or not isinstance(transform, dict):
                continue
            position = transform.get("position")
            scale = transform.get("scale")
            half_extents = physics.get("half_extents")
            if (not isinstance(position, list) or len(position) != 3
                    or not isinstance(scale, list) or len(scale) != 3
                    or not isinstance(half_extents, list) or len(half_extents) != 3
                    or any(not isinstance(value, (int, float)) or not math.isfinite(value)
                           for value in position + scale + half_extents)
                    or any(value < 0 for value in half_extents)):
                scene_obstacle_context_complete = False
                continue
            existing_static_colliders.append({
                "entity_id": f'{scene_item["path"]}::{entity.get("id", entity.get("name", "unknown"))}',
                "position": position,
                "half_extents": [half_extents[index] * abs(scale[index]) for index in range(3)],
                "is_static": True,
            })
            if len(existing_static_colliders) >= 500:
                scene_obstacle_context_complete = False
                break
        if len(existing_static_colliders) >= 500:
            break

    if scene_summaries and len(context) < 29:
        scene_context = {"path": "__aige_scene_structure__.json",
                         "content": json.dumps(scene_summaries, ensure_ascii=False)}
        if total_bytes + len(scene_context["content"].encode("utf-8")) <= context_budget_bytes:
            context.append(scene_context)
            total_bytes += len(scene_context["content"].encode("utf-8"))
    if len(context) < 30 and total_bytes + capability_context_bytes <= 65536:
        context.append(capability_context)
        total_bytes += capability_context_bytes
    context_report = build_project_context_report(
        inspected, context, total_bytes, relationships
    )
    try:
        proposed = generate_actions(task["instruction"], context, request.provider)
        parsed_actions = [PlannedAction.model_validate(item) for item in proposed]
        if not 1 <= len(parsed_actions) <= 1000:
            raise ValueError("The provider returned an invalid action count (maximum 1000)")
    except ProviderError as exc:
        raise HTTPException(status_code=503, detail=str(exc)) from exc
    except (ValueError, TypeError) as exc:
        raise HTTPException(status_code=502, detail=f"Provider returned an invalid plan: {exc}") from exc

    # Bounded completion passes: inspect the generated plan, ask only for
    # requested domains that are still incomplete, then re-evaluate the merged plan.
    # This never executes or approves actions; the normal human approval remains.
    completion_state = {
        "status": "review_required",
        "rounds": 0,
        "max_rounds": MAX_COMPLETION_ROUNDS,
        "attempted_domains": [],
        "added_actions": 0,
        "duplicate_actions": 0,
        "conflicting_actions": 0,
        "stop_reason": "round_limit",
    }
    attempted_domains = set()
    for completion_round in range(MAX_COMPLETION_ROUNDS):
        current_actions = [
            action.model_dump(exclude_none=True) for action in parsed_actions
        ]
        current_report = build_task_decomposition_report(
            task["instruction"], inspected["files"], current_actions
        )
        gaps = completion_candidates(current_report, set())
        if not gaps:
            completion_state["status"] = (
                "covered" if current_report["status"] == "covered" else "review_required"
            )
            completion_state["stop_reason"] = (
                "covered" if current_report["status"] == "covered" else "no_completable_gaps"
            )
            break

        attempted_domains.update(item["domain"] for item in gaps)
        completion_state["attempted_domains"] = sorted(attempted_domains)
        completion_context = build_completion_context(
            capability_catalog(), current_actions, gaps, context
        )
        if completion_context is None:
            completion_state["stop_reason"] = "completion_context_limit"
            break

        completion_state["rounds"] = completion_round + 1
        try:
            completion_proposal = generate_actions(
                build_completion_instruction(task["instruction"], gaps),
                completion_context,
                request.provider,
            )
            if not isinstance(completion_proposal, list) or len(completion_proposal) > 100:
                raise ValueError("The provider returned an invalid completion action list")
            completion_actions = [
                PlannedAction.model_validate(item).model_dump(exclude_none=True)
                for item in completion_proposal
            ]
        except ProviderError as exc:
            completion_state["stop_reason"] = "provider_unavailable"
            completion_state["provider_error"] = str(exc)
            break
        except (ValueError, TypeError) as exc:
            completion_state["stop_reason"] = "invalid_completion"
            completion_state["provider_error"] = str(exc)
            break

        merged_actions, duplicate_count, conflict_count = merge_completion_actions(
            current_actions, completion_actions
        )
        new_action_count = len(merged_actions) - len(current_actions)
        completion_state["duplicate_actions"] += duplicate_count
        completion_state["conflicting_actions"] += conflict_count
        if new_action_count == 0:
            completion_state["stop_reason"] = (
                "conflicting_or_duplicate_only" if duplicate_count or conflict_count
                else "no_new_actions"
            )
            break
        if len(merged_actions) > 1000:
            completion_state["stop_reason"] = "plan_action_limit"
            break

        candidate_actions = [PlannedAction.model_validate(item) for item in merged_actions]
        try:
            validate_plan_reference_order(candidate_actions)
        except ValueError as exc:
            completion_state["stop_reason"] = "invalid_completion_references"
            completion_state["provider_error"] = str(exc)
            break
        parsed_actions = candidate_actions
        completion_state["added_actions"] += new_action_count

    final_actions = [
        action.model_dump(exclude_none=True) for action in parsed_actions
    ]
    decomposition_report = build_task_decomposition_report(
        task["instruction"], inspected["files"], final_actions
    )
    final_gaps = completion_candidates(decomposition_report, set())
    completion_state["remaining_domains"] = [
        item["domain"] for item in final_gaps
    ]
    if not final_gaps and decomposition_report["status"] == "covered":
        completion_state["status"] = "covered"
        if completion_state["stop_reason"] == "round_limit":
            completion_state["stop_reason"] = "covered"
    elif completion_state["stop_reason"] == "round_limit":
        completion_state["status"] = "review_required"
    completion_state["unsupported_domains"] = [
        item["domain"] for item in decomposition_report["domains"]
        if item.get("support") == "unsupported"
    ]
    reference_report = build_plan_reference_report(
        inspected["files"],
        [action.model_dump(exclude_none=True) for action in parsed_actions],
    )

    # Use the same normalization and safety validation as manually submitted plans.
    # In particular, expand create_composite into editor-supported primitive actions
    # before the plan can be approved and serialized to the local editor bridge.
    try:
        result = propose_plan(
            task_id,
            PlanRequest(actions=parsed_actions, provider=request.provider,
                        existing_static_colliders=existing_static_colliders,
                        scene_obstacle_context_complete=scene_obstacle_context_complete),
        )
        task = read_task(task_id)
        task["project_context_report"] = context_report
        task["execution_plan"] = build_execution_plan(task.get("plan", []))
        result["execution_plan"] = task["execution_plan"]
        task["task_decomposition_report"] = decomposition_report
        task["plan_completion_report"] = completion_state
        task["plan_reference_report"] = reference_report
        task["updated_at"] = datetime.now(timezone.utc).isoformat()
        task_path(task_id).write_text(
            json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8"
        )
        audit({
            "event": "ai_plan_completion_finished",
            "task_id": task_id,
            "status": completion_state["status"],
            "rounds": completion_state["rounds"],
            "added_actions": completion_state["added_actions"],
            "stop_reason": completion_state["stop_reason"],
        })
        audit({
            "event": "project_context_report_created",
            "task_id": task_id,
            "status": context_report["status"],
            "files_included": context_report["files_included"],
            "files_omitted": context_report["files_omitted"],
        })
        result["project_context_report"] = context_report
        result["task_decomposition_report"] = decomposition_report
        result["plan_completion_report"] = completion_state
        result["plan_reference_report"] = reference_report
        return result
    except HTTPException as exc:
        if exc.status_code == 422:
            raise HTTPException(
                status_code=502,
                detail=f"Provider returned an invalid plan: {exc.detail}",
            ) from exc
        raise

@app.get("/api/policy")
def policy():
    return {
        "autonomy": "bounded",
        "allowed": ["read_project_context", "propose_patch", "write_inside_project_workspace", "run_allowlisted_tests"],
        "approval_required": ["delete_project", "install_dependency", "change_credentials", "publish_build"],
        "shell_access": "disabled_by_default",
        "task_execution": "disabled_until_provider_and_patch_review_are_configured"
    }


def publish_staged_editor_batch(task_id: str, task: dict, batch_index: int) -> dict:
    """Publish exactly one explicitly approved batch and its generated assets."""
    state = task.get("staged_batch_state")
    if not isinstance(state, dict):
        raise HTTPException(status_code=409, detail="Task has no staged batch sequence")
    batches = state.get("batches")
    actions = state.get("editor_actions")
    generated_assets = state.get("generated_assets")
    batch_id = state.get("batch_id")
    if (not isinstance(batches, list) or not isinstance(actions, list)
            or not isinstance(generated_assets, dict)
            or not isinstance(batch_id, str)
            or not 1 <= batch_index <= len(batches)):
        raise HTTPException(status_code=409, detail="Staged batch state is invalid")
    batch = batches[batch_index - 1]
    indices = batch.get("action_indices") if isinstance(batch, dict) else None
    if not isinstance(indices, list) or not indices:
        raise HTTPException(status_code=409, detail="Staged batch is empty or malformed")
    selected = []
    for index in indices:
        if type(index) is not int or not 0 <= index < len(actions):
            raise HTTPException(status_code=409, detail="Staged batch action index is invalid")
        action = actions[index]
        if not isinstance(action, list) or not action:
            raise HTTPException(status_code=409, detail="Staged editor action is malformed")
        selected.append(tuple(action))
    lines = [f"AIGE_APPROVED_PLAN_V2\t{batch_id}\t{batch_index}\t{len(batches)}",
             task_id, str(len(selected))]
    selected_assets = []
    for action in selected:
        if action[0] == "CREATE_PRIMITIVE":
            _, target, _primitive, asset_path = action
            lines.append("\t".join(("SET_MESH", target, asset_path)))
            selected_assets.append(asset_path)
        elif action[0] == "CREATE_LUA_SCRIPT":
            _, target, asset_path, _content = action
            lines.append("\t".join(("ATTACH_LUA_SCRIPT", target, asset_path)))
            selected_assets.append(asset_path)
        else:
            lines.append("\t".join(action))
    payload = "\n".join(lines) + "\n"
    digest = hashlib.sha256(payload.encode("utf-8")).hexdigest()

    root = task_project_root(task)
    ai_dir = root / ".aige" / "ai"
    resolved_ai_dir = ai_dir.resolve()
    if root not in resolved_ai_dir.parents:
        raise HTTPException(status_code=400, detail="AI handoff directory escapes the project")
    ai_dir.mkdir(parents=True, exist_ok=True)
    plan_file = ai_dir / "approved.plan"
    if plan_file.exists() or plan_file.is_symlink():
        raise HTTPException(status_code=409, detail="An approved plan is already waiting for the editor")

    assets_root = (root / "Assets").resolve()
    if root not in assets_root.parents:
        raise HTTPException(status_code=400, detail="Assets directory escapes the project")
    created_files = []
    temporary_file = ai_dir / f"{task_id}.batch-{batch_index}.tmp"
    try:
        for asset_path in selected_assets:
            relative = Path(asset_path)
            if relative.is_absolute() or not relative.parts or ".." in relative.parts:
                raise HTTPException(status_code=422, detail="Generated asset path is unsafe")
            candidate = assets_root.joinpath(*relative.parts)
            cursor = assets_root
            for part in relative.parts:
                cursor = cursor / part
                if cursor.is_symlink():
                    raise HTTPException(status_code=422, detail="Generated asset path cannot contain symlinks")
            resolved_parent = candidate.parent.resolve()
            if assets_root != resolved_parent and assets_root not in resolved_parent.parents:
                raise HTTPException(status_code=422, detail="Generated asset path escapes Assets")
            final_path = resolved_parent / candidate.name
            content = generated_assets.get(asset_path)
            if not isinstance(content, str):
                raise HTTPException(status_code=409, detail="Generated asset content is missing")
            final_path.parent.mkdir(parents=True, exist_ok=True)
            with final_path.open("x", encoding="utf-8", newline="") as handle:
                created_files.append(final_path)
                handle.write(content)
        temporary_file.write_text(payload, encoding="utf-8")
        os.replace(temporary_file, plan_file)
    except Exception as exc:
        temporary_file.unlink(missing_ok=True)
        for created in reversed(created_files):
            created.unlink(missing_ok=True)
        if isinstance(exc, HTTPException):
            raise
        raise HTTPException(status_code=500, detail="Could not publish staged editor batch") from exc

    state.setdefault("batch_digests", {})[str(batch_index)] = digest
    state["current_batch_index"] = batch_index
    state["next_batch_index"] = batch_index + 1
    return {
        "batch_id": batch_id, "batch_index": batch_index,
        "batch_count": len(batches), "action_count": len(selected),
        "content_sha256": digest,
    }


@app.post("/api/tasks/{task_id}/approve")
def approve_plan(task_id: str, request: ApprovalRequest):
    """Approve a bounded editor plan and publish a one-shot local handoff file."""
    if request.confirm is not True:
        raise HTTPException(status_code=400, detail="Explicit confirmation is required")
    task = read_task(task_id)
    if task.get("status") != "planned" or not task.get("plan"):
        raise HTTPException(status_code=409, detail="Only a non-empty planned task can be approved")

    # Do not silently approve scene creation until the native editor handoff supports it.
    editor_actions = []
    script_updates = []
    for action in task["plan"]:
        action_type = action.get("type")
        if action_type == "create_scene":
            scene_name = action.get("name", "")
            if (not isinstance(scene_name, str) or not scene_name or len(scene_name) > 64 or
                    any(ch not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-" for ch in scene_name) or
                    scene_name.strip() != scene_name):
                raise HTTPException(status_code=422, detail="Scene name may contain only letters, numbers, spaces, hyphens and underscores")
            if sum(1 for item in task["plan"] if item.get("type") == "create_scene") > 1:
                raise HTTPException(status_code=422, detail="A plan can create only one scene")
            if any(item.get("type") == "update_lua_script" for item in task["plan"]):
                raise HTTPException(status_code=422, detail="Scene creation cannot be combined with Lua script replacement")
            editor_actions.append(("CREATE_SCENE", scene_name))
        elif action_type == "create_terrain":
            name = action.get("name", "")
            width, depth = action.get("terrain_width"), action.get("terrain_depth")
            cell, seed = action.get("terrain_cell_size"), action.get("terrain_seed")
            amplitude, frequency = action.get("terrain_amplitude"), action.get("terrain_frequency")
            octaves, position = action.get("terrain_octaves"), action.get("position") or [0.0, 0.0, 0.0]
            if (not isinstance(name, str) or not name or len(name) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in name)):
                raise HTTPException(status_code=422, detail="Terrain name contains unsupported characters")
            if (not isinstance(width, int) or isinstance(width, bool) or not 2 <= width <= 1025 or
                    not isinstance(depth, int) or isinstance(depth, bool) or not 2 <= depth <= 1025 or width * depth > 1048576 or
                    not isinstance(cell, (int, float)) or isinstance(cell, bool) or not math.isfinite(cell) or not 0.1 <= cell <= 100.0 or
                    not isinstance(seed, int) or isinstance(seed, bool) or not 0 <= seed <= 4294967040 or
                    not isinstance(amplitude, (int, float)) or isinstance(amplitude, bool) or not math.isfinite(amplitude) or not 0 <= amplitude <= 1000.0 or
                    not isinstance(frequency, (int, float)) or isinstance(frequency, bool) or not math.isfinite(frequency) or not 0.001 <= frequency <= 10.0 or
                    not isinstance(octaves, int) or isinstance(octaves, bool) or not 1 <= octaves <= 8 or
                    not isinstance(position, list) or len(position) != 3 or
                    any(not isinstance(v, (int, float)) or isinstance(v, bool) or not math.isfinite(v) or abs(v) > 100000 for v in position)):
                raise HTTPException(status_code=422, detail="Terrain parameters are outside supported ranges")
            editor_actions.append(("CREATE_TERRAIN", name, str(width), str(depth), str(cell),
                                   str(seed), str(amplitude), str(frequency), str(octaves),
                                   *(str(v) for v in position)))
        elif action_type == "create_entity":
            name = action.get("name", "")
            if (not isinstance(name, str) or not name or len(name) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in name)):
                raise HTTPException(status_code=422, detail="Entity name contains unsupported characters")
            editor_actions.append(("CREATE_ENTITY", name))
        elif action_type == "create_primitive":
            target = action.get("entity_id", "")
            primitive = action.get("primitive")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Primitive target must be an entity name")
            if primitive not in {"cube", "plane", "sphere", "cylinder", "cone"}:
                raise HTTPException(status_code=422, detail="Primitive must be cube, plane, or sphere")
            relative_path = f"AIGE_Generated/{task_id}_{primitive}_{len(editor_actions)}.obj"
            editor_actions.append(("CREATE_PRIMITIVE", target, primitive, relative_path))
        elif action_type == "set_mesh":
            target = action.get("entity_id", "")
            mesh_path = action.get("asset_path", "")
            relative = Path(mesh_path) if isinstance(mesh_path, str) else Path("/")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Mesh target must be an entity name")
            if (not isinstance(mesh_path, str) or not mesh_path or len(mesh_path) > 240 or
                    relative.is_absolute() or ".." in relative.parts or "." in relative.parts or
                    "\\" in mesh_path or ":" in mesh_path or relative.suffix.lower() != ".obj"):
                raise HTTPException(status_code=422, detail="Mesh path must be a relative .obj path inside Assets")
            editor_actions.append(("SET_MESH", target, mesh_path))
        elif action_type == "set_material":
            target = action.get("entity_id", "")
            color = action.get("base_color")
            roughness = action.get("roughness", 0.5)
            metallic = action.get("metallic", 0.0)
            if not isinstance(target, str) or not target or len(target) > 80:
                raise HTTPException(status_code=422, detail="Material target must be an entity name")
            if (not isinstance(color, list) or len(color) != 3 or
                any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or not 0 <= v <= 1 for v in color) or
                not isinstance(roughness, (int, float)) or not 0.04 <= roughness <= 1 or
                not isinstance(metallic, (int, float)) or not 0 <= metallic <= 1):
                raise HTTPException(status_code=422, detail="Material values are outside supported ranges")
            editor_actions.append(("SET_MATERIAL", target, *(str(v) for v in color), str(roughness), str(metallic)))
        elif action_type == "set_physics":
            target = action.get("entity_id", "")
            extents = action.get("half_extents")
            mass = action.get("mass")
            restitution = action.get("restitution")
            use_gravity = action.get("use_gravity")
            is_static = action.get("is_static")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Physics target must be an entity name")
            if (not isinstance(extents, list) or len(extents) != 3 or
                    any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or not 0.05 <= v <= 1000.0 for v in extents) or
                    not isinstance(mass, (int, float)) or not __import__("math").isfinite(mass) or not 0.05 <= mass <= 10000.0 or
                    not isinstance(restitution, (int, float)) or not __import__("math").isfinite(restitution) or not 0.0 <= restitution <= 1.0 or
                    not isinstance(use_gravity, bool) or not isinstance(is_static, bool)):
                raise HTTPException(status_code=422, detail="Physics values are outside supported ranges")
            editor_actions.append(("SET_PHYSICS", target, str(mass), str(restitution),
                                   "1" if use_gravity else "0", "1" if is_static else "0",
                                   *(str(v) for v in extents)))
        elif action_type == "set_camera":
            target = action.get("entity_id", "")
            fov = action.get("fov_degrees")
            near_plane = action.get("near_plane")
            far_plane = action.get("far_plane")
            primary = action.get("primary")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Camera target must be an entity name")
            if (not isinstance(fov, (int, float)) or not __import__("math").isfinite(fov) or
                    not 1.0 <= fov <= 179.0 or
                    not isinstance(near_plane, (int, float)) or not __import__("math").isfinite(near_plane) or
                    not 0.001 <= near_plane <= 999999.0 or
                    not isinstance(far_plane, (int, float)) or not __import__("math").isfinite(far_plane) or
                    not near_plane < far_plane <= 100000.0 or
                    not isinstance(primary, bool)):
                raise HTTPException(status_code=422, detail="Camera values are outside supported ranges")
            editor_actions.append(("SET_CAMERA", target, str(fov), str(near_plane),
                                   str(far_plane), "1" if primary else "0"))
        elif action_type == "set_interactable":
            target = action.get("entity_id", "")
            enabled = action.get("interactable_enabled")
            prompt = action.get("interaction_prompt")
            distance = action.get("interaction_max_distance")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Interactable target must be an entity name")
            if (not isinstance(enabled, bool) or not isinstance(prompt, str) or
                    not prompt.strip() or len(prompt) > 127 or
                    any(ch in prompt for ch in "\r\n\t") or
                    not isinstance(distance, (int, float)) or isinstance(distance, bool) or
                    not math.isfinite(distance) or not 0.0 < distance <= 1000.0):
                raise HTTPException(status_code=422, detail="Interactable values are outside supported ranges")
            editor_actions.append(("SET_INTERACTABLE", target,
                                   "1" if enabled else "0", str(distance), prompt))
        elif action_type == "set_health":
            target = action.get("entity_id", "")
            current = action.get("health_current")
            maximum = action.get("health_maximum")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Health target must be an entity name")
            if (not isinstance(current, (int, float)) or isinstance(current, bool) or
                    not math.isfinite(current) or not 0.0 <= current <= 1000000.0 or
                    not isinstance(maximum, (int, float)) or isinstance(maximum, bool) or
                    not math.isfinite(maximum) or not 0.0 < maximum <= 1000000.0 or
                    current > maximum):
                raise HTTPException(status_code=422, detail="Health values are outside supported ranges")
            editor_actions.append(("SET_HEALTH", target, str(current), str(maximum)))
        elif action_type == "set_directional_light":
            target = action.get("entity_id", "")
            color = action.get("light_color")
            intensity = action.get("intensity")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Directional light target must be an entity name")
            if (not isinstance(color, list) or len(color) != 3 or
                    any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or not 0 <= v <= 1 for v in color) or
                    not isinstance(intensity, (int, float)) or not __import__("math").isfinite(intensity) or not 0 <= intensity <= 100):
                raise HTTPException(status_code=422, detail="Directional light values are outside supported ranges")
            editor_actions.append(("SET_DIRECTIONAL_LIGHT", target,
                                   *(str(v) for v in color), str(intensity)))
        elif action_type == "set_transform":
            target = action.get("entity_id", "")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Transform target must be an entity name")
            vectors = []
            for key in ("position", "rotation", "scale"):
                vector = action.get(key)
                if vector is not None and (len(vector) != 3 or any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or abs(v) > 100000 for v in vector)):
                    raise HTTPException(status_code=422, detail="Transform vectors must contain 3 finite bounded numbers")
                vectors.extend([str(v) for v in vector] if vector is not None else ["", "", ""])
            if action.get("scale") is not None and any(v <= 0 for v in action["scale"]):
                raise HTTPException(status_code=422, detail="Scale values must be positive")
            terrain_target = action.get("terrain_entity_id")
            if terrain_target is not None and (
                    not isinstance(terrain_target, str) or not terrain_target or len(terrain_target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in terrain_target)):
                raise HTTPException(status_code=422, detail="Terrain entity target must be a valid entity name")
            if terrain_target is not None and action.get("position") is None:
                raise HTTPException(status_code=422, detail="Terrain-aware placement requires a position")
            if all(value == "" for value in vectors):
                raise HTTPException(status_code=422, detail="Transform must change at least one vector")
            footprint = action.get("terrain_footprint_half_extents")
            max_slope = action.get("terrain_max_slope_degrees")
            max_height_variation = action.get("terrain_max_height_variation")
            has_footprint = footprint is not None or max_slope is not None or max_height_variation is not None
            if has_footprint:
                if (not terrain_target or not isinstance(footprint, list) or len(footprint) != 2 or
                        any(not isinstance(v, (int, float)) or not __import__("math").isfinite(v) or not 0 < v <= 1000 for v in footprint) or
                        not isinstance(max_slope, (int, float)) or not __import__("math").isfinite(max_slope) or not 0 <= max_slope <= 89 or
                        not isinstance(max_height_variation, (int, float)) or not __import__("math").isfinite(max_height_variation) or not 0 <= max_height_variation <= 1000):
                    raise HTTPException(status_code=422, detail="Construction footprint constraints are invalid")
            auto_place = action.get("auto_place") is True
            if auto_place and terrain_target and not has_footprint:
                raise HTTPException(
                    status_code=422,
                    detail={"code": "terrain_auto_placement_requires_footprint",
                            "message": "Terrain auto-placement requires terrain_footprint_half_extents, terrain_max_slope_degrees, and terrain_max_height_variation."},
                )
            if terrain_target and has_footprint:
                transform_fields = ["SET_TRANSFORM", target, *vectors, terrain_target,
                                    *(str(v) for v in footprint), str(max_slope),
                                    str(max_height_variation)]
                if auto_place:
                    search_radius = action.get("placement_search_radius") if action.get("placement_search_radius") is not None else 4.0
                    grid_step = action.get("placement_grid_step") if action.get("placement_grid_step") is not None else 1.0
                    clearance = action.get("placement_clearance") if action.get("placement_clearance") is not None else 0.0
                    candidate_budget = action.get("placement_candidate_budget") if action.get("placement_candidate_budget") is not None else 256
                    transform_fields.extend([
                        "AUTO", str(search_radius), str(grid_step), str(clearance),
                        str(candidate_budget),
                    ])
                editor_actions.append(tuple(transform_fields))
            elif terrain_target:
                editor_actions.append(("SET_TRANSFORM", target, *vectors, terrain_target))
            else:
                editor_actions.append(("SET_TRANSFORM", target, *vectors))
        elif action_type in {"attach_lua_script", "create_lua_script", "update_lua_script"}:
            target = action.get("entity_id", "")
            script_path = action.get("script_path", "")
            if (not isinstance(target, str) or not target or len(target) > 80 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in target)):
                raise HTTPException(status_code=422, detail="Script target must be an entity name")
            script = Path(script_path)
            if (not isinstance(script_path, str) or not script_path or len(script_path) > 240 or
                    script.is_absolute() or ".." in script.parts or "." in script.parts or
                    "\\" in script_path or ":" in script_path or script.suffix.lower() != ".lua"):
                raise HTTPException(status_code=422, detail="Script path must be a relative .lua path inside Assets")
            if action_type == "create_lua_script":
                content = action.get("script_content")
                if not isinstance(content, str) or not content.strip() or len(content.encode("utf-8")) > 16384 or chr(0) in content:
                    raise HTTPException(status_code=422, detail="Generated Lua source must be non-empty text up to 16 KB")
                editor_actions.append(("CREATE_LUA_SCRIPT", target, script_path, content))
            elif action_type == "update_lua_script":
                content = action.get("script_content")
                expected_hash = action.get("script_before_sha256")
                if (not isinstance(content, str) or not content.strip()
                        or len(content.encode("utf-8")) > 16384 or chr(0) in content
                        or not isinstance(expected_hash, str)
                        or not re.fullmatch(r"[0-9a-f]{64}", expected_hash)
                        or not script.parts or script.parts[0].casefold() != "scripts"):
                    raise HTTPException(status_code=422, detail="Updated Lua source or snapshot hash is invalid")
                script_updates.append((script_path, content, expected_hash))
                editor_actions.append(("UPDATE_LUA_SCRIPT", target, script_path))
            else:
                editor_actions.append(("ATTACH_LUA_SCRIPT", target, script_path))
        else:
            raise HTTPException(status_code=422, detail=f"Editor bridge does not support action type: {action_type}")

    if not editor_actions:
        raise HTTPException(status_code=422, detail="Approved plan contains no supported editor actions")

    root = task_project_root(task)
    aige_dir = root / ".aige"
    resolved_aige_dir = aige_dir.resolve()
    if root not in resolved_aige_dir.parents:
        raise HTTPException(status_code=400, detail="AI handoff directory escapes the project")
    aige_dir.mkdir(parents=True, exist_ok=True)
    ai_dir = aige_dir / "ai"
    resolved_ai_dir = ai_dir.resolve()
    if root not in resolved_ai_dir.parents:
        raise HTTPException(status_code=400, detail="AI handoff directory escapes the project")
    ai_dir.mkdir(parents=True, exist_ok=True)
    resolved_ai_dir = ai_dir.resolve()
    if root not in resolved_ai_dir.parents:
        raise HTTPException(status_code=400, detail="AI handoff directory escapes the project")
    plan_file = resolved_ai_dir / "approved.plan"
    if plan_file.exists():
        raise HTTPException(status_code=409, detail="An approved plan is already waiting for the editor")

    pending_updates = []
    seen_update_paths = set()
    assets_root_for_updates = (root / "Assets").resolve()
    if script_updates and root not in assets_root_for_updates.parents:
        raise HTTPException(status_code=400, detail="Assets directory escapes the project")
    for asset_path, content, expected_hash in script_updates:
        relative = Path(asset_path)
        candidate = assets_root_for_updates.joinpath(*relative.parts)
        cursor = assets_root_for_updates
        for part in relative.parts:
            cursor = cursor / part
            if cursor.is_symlink():
                raise HTTPException(status_code=422, detail="Updated Lua script path cannot contain symlinks")
        if not candidate.is_file():
            raise HTTPException(status_code=409, detail="Updated Lua script no longer exists")
        final_path = candidate.resolve(strict=True)
        if assets_root_for_updates not in final_path.parents:
            raise HTTPException(status_code=422, detail="Updated Lua script resolves outside Assets")
        normalized_update_path = final_path.as_posix().casefold()
        if normalized_update_path in seen_update_paths:
            raise HTTPException(status_code=422, detail="A plan cannot update the same Lua script more than once")
        seen_update_paths.add(normalized_update_path)
        old_bytes = final_path.read_bytes()
        if hashlib.sha256(old_bytes).hexdigest() != expected_hash:
            raise HTTPException(status_code=409, detail=f"Lua script changed after the proposal was created: {asset_path}")
        backup_root = resolved_ai_dir / "backups" / task_id
        backup_path = backup_root.joinpath(*relative.parts)
        staged_root = resolved_ai_dir / "staged" / task_id
        staged_path = staged_root.joinpath(*relative.parts)
        if backup_path.exists() or staged_path.exists():
            raise HTTPException(status_code=409, detail="Lua update backup or staged file already exists")
        pending_updates.append((final_path, content.encode("utf-8"), old_bytes, backup_path, staged_path))

    generated_files = []
    seen_generated_asset_paths = set()
    for action in editor_actions:
        if action[0] == "CREATE_LUA_SCRIPT":
            _, _target, asset_path, content = action
        elif action[0] == "CREATE_PRIMITIVE":
            _, _target, primitive, asset_path = action
            content = generate_primitive_obj(primitive)
        else:
            continue
        assets_root = (root / "Assets").resolve()
        if root not in assets_root.parents:
            raise HTTPException(status_code=400, detail="Assets directory escapes the project")
        target_path = assets_root.joinpath(*Path(asset_path).parts)
        resolved_parent = target_path.parent.resolve()
        if assets_root != resolved_parent and assets_root not in resolved_parent.parents:
            raise HTTPException(status_code=422, detail="Generated asset path escapes Assets")
        final_path = resolved_parent / target_path.name
        normalized_asset_path = final_path.resolve(strict=False).as_posix().casefold()
        if normalized_asset_path in seen_generated_asset_paths:
            raise HTTPException(
                status_code=422,
                detail=f"Approved plan generates the same asset path more than once: {asset_path}",
            )
        seen_generated_asset_paths.add(normalized_asset_path)
        if final_path.exists():
            raise HTTPException(status_code=409, detail=f"Refusing to overwrite existing asset: {asset_path}")
        generated_files.append((final_path, content))

    if not editor_actions:
        raise HTTPException(status_code=422, detail="Approved editor batch must contain at least one action")
    if len(editor_actions) > 100:
        if script_updates or len(editor_actions) != len(task["plan"]):
            raise HTTPException(
                status_code=422,
                detail="Large staged plans require one-to-one native actions and cannot replace existing Lua scripts",
            )
        preview = build_execution_plan(task["plan"])["batch_preview"]
        batch_id = f"batch-{uuid4().hex}"
        generated_assets = {}
        for final_path, content in generated_files:
            try:
                asset_path = final_path.relative_to((root / "Assets").resolve()).as_posix()
            except ValueError as exc:
                raise HTTPException(status_code=422, detail="Generated asset path escapes Assets") from exc
            generated_assets[asset_path] = content
        task["staged_batch_state"] = {
            "batch_id": batch_id,
            "batches": preview["batches"],
            "editor_actions": [list(action) for action in editor_actions],
            "generated_assets": generated_assets,
            "batch_digests": {},
            "current_batch_index": 0,
            "next_batch_index": 1,
        }
        published = publish_staged_editor_batch(task_id, task, 1)
        now = datetime.now(timezone.utc).isoformat()
        task["status"] = "approved"
        task["approved_at"] = now
        task["updated_at"] = now
        task["editor_action_count"] = len(editor_actions)
        task["published_batch"] = published
        task["note"] = (
            f"Batch 1/{preview['batch_count']} was explicitly approved and published. "
            "The next batch remains locked until the Editor receipt and journal are verified."
        )
        task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
        audit({"event": "plan_batch_approved", "task_id": task_id,
               "batch_index": 1, "batch_count": preview["batch_count"],
               "action_count": published["action_count"]})
        return public_task_view(task)

    batch_id = f"batch-{uuid4().hex}"
    lines = [f"AIGE_APPROVED_PLAN_V2\t{batch_id}\t1\t1", task_id, str(len(editor_actions))]
    for action in editor_actions:
        if action[0] == "CREATE_PRIMITIVE":
            _, target, _primitive, mesh_path = action
            lines.append("\t".join(("SET_MESH", target, mesh_path)))
        elif action[0] == "CREATE_LUA_SCRIPT":
            _, target, script_path, _content = action
            lines.append("\t".join(("ATTACH_LUA_SCRIPT", target, script_path)))
        else:
            lines.append("\t".join(action))
    payload = "\n".join(lines) + "\n"
    content_sha256 = hashlib.sha256(payload.encode("utf-8")).hexdigest()
    temporary_file = resolved_ai_dir / f"{task_id}.tmp"
    created_files = []
    applied_updates = []
    try:
        for final_path, content in generated_files:
            final_path.parent.mkdir(parents=True, exist_ok=True)
            # Exclusive creation is atomic: a concurrent or pre-existing file is never overwritten.
            with final_path.open("x", encoding="utf-8", newline="") as handle:
                created_files.append(final_path)
                handle.write(content)
        for final_path, content_bytes, old_bytes, backup_path, staged_path in pending_updates:
            backup_path.parent.mkdir(parents=True, exist_ok=True)
            staged_path.parent.mkdir(parents=True, exist_ok=True)
            if (resolved_ai_dir not in backup_path.parent.resolve().parents
                    or resolved_ai_dir not in staged_path.parent.resolve().parents):
                raise HTTPException(status_code=400, detail="Lua backup or staging path escapes the AI data directory")
            with backup_path.open("xb") as backup_handle:
                # Track the path immediately after exclusive creation so rollback also
                # removes a partially written backup if a later write/flush/fsync fails.
                applied_updates.append((backup_path, staged_path))
                backup_handle.write(old_bytes)
                backup_handle.flush()
                os.fsync(backup_handle.fileno())
            with staged_path.open("xb") as staged_handle:
                staged_handle.write(content_bytes)
                staged_handle.flush()
                os.fsync(staged_handle.fileno())

        temporary_file.write_text(payload, encoding="utf-8")
        os.replace(temporary_file, plan_file)
    except Exception as exc:
        temporary_file.unlink(missing_ok=True)
        for created_path in created_files:
            created_path.unlink(missing_ok=True)
        for backup_path, staged_path in reversed(applied_updates):
            backup_path.unlink(missing_ok=True)
            staged_path.unlink(missing_ok=True)
            # Remove empty per-task and category directories created by this attempt.
            for candidate in (backup_path.parent, staged_path.parent):
                while candidate != resolved_ai_dir and resolved_ai_dir in candidate.parents:
                    try:
                        candidate.rmdir()
                    except OSError:
                        break
                    candidate = candidate.parent
        if isinstance(exc, HTTPException):
            raise
        raise HTTPException(status_code=500, detail="Could not publish approved plan and generated scripts") from exc

    now = datetime.now(timezone.utc).isoformat()
    task["status"] = "approved"
    task["approved_at"] = now
    if task.get("repair_proposal_status") == "proposed":
        task["repair_proposal_status"] = "approved"
        history = task.get("repair_history", [])
        if isinstance(history, list) and history and isinstance(history[-1], dict):
            history[-1]["status"] = "approved"
            history[-1]["approved_at"] = now
    task["updated_at"] = now
    task["editor_action_count"] = len(editor_actions)
    task["published_batch"] = {
        "batch_id": batch_id, "batch_index": 1, "batch_count": 1,
        "action_count": len(editor_actions), "content_sha256": content_sha256,
    }
    task["note"] = "Human-approved plan published to the local editor bridge. Waiting for AIGE to apply it."
    task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
    audit({
        "event": "plan_approved", "task_id": task_id, "action_count": len(editor_actions),
        "updated_lua_scripts": [item[0] for item in script_updates],
    })
    return task


@app.post("/api/tasks/{task_id}/approve-next-batch")
def approve_next_batch(task_id: str, request: ApprovalRequest):
    """Explicitly approve the next staged batch after verifying the prior Editor receipt."""
    if request.confirm is not True:
        raise HTTPException(status_code=400, detail="Explicit confirmation is required")
    task = read_task(task_id)
    state = task.get("staged_batch_state")
    if task.get("status") != "approved" or not isinstance(state, dict):
        raise HTTPException(status_code=409, detail="Task has no active staged approval sequence")
    batches = state.get("batches")
    current_index = state.get("current_batch_index")
    next_index = state.get("next_batch_index")
    if (not isinstance(batches, list) or type(current_index) is not int
            or type(next_index) is not int or next_index != current_index + 1
            or not 1 <= current_index <= len(batches)):
        raise HTTPException(status_code=409, detail="Staged batch sequence state is invalid")
    if next_index > len(batches):
        raise HTTPException(status_code=409, detail="All batches have already been published")
    digest = state.get("batch_digests", {}).get(str(current_index))
    previous = batches[current_index - 1]
    try:
        from .batch_handoff import verify_completed_batch
        root = task_project_root(task)
        result = verify_completed_batch(
            root / ".aige" / "ai",
            task_id=task_id,
            batch_id=state["batch_id"],
            batch_index=current_index,
            batch_count=len(batches),
            action_count=previous["action_count"],
            content_sha256=digest,
        )
    except (KeyError, TypeError, ValueError):
        raise HTTPException(status_code=409, detail="Previous batch verification data is invalid")
    if not result.get("verified"):
        raise HTTPException(
            status_code=409,
            detail={"code": "previous_batch_not_verified", "reason": result.get("reason")},
        )
    published = publish_staged_editor_batch(task_id, task, next_index)
    now = datetime.now(timezone.utc).isoformat()
    task["updated_at"] = now
    task["published_batch"] = published
    task["note"] = (
        f"Batch {next_index}/{len(batches)} was explicitly approved and published. "
        "The following batch remains locked until this batch is verified."
    )
    task_path(task_id).write_text(json.dumps(task, ensure_ascii=False, indent=2), encoding="utf-8")
    audit({"event": "plan_batch_approved", "task_id": task_id,
           "batch_index": next_index, "batch_count": len(batches),
           "action_count": published["action_count"]})
    return public_task_view(task)


app.include_router(repairs_router)
app.include_router(scene_repairs_router)
