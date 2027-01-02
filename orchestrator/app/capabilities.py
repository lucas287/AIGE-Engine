"""Single source of truth for AI Creator capability coverage.

This registry distinguishes native editor actions, Lua-composable gameplay,
partial systems, and capabilities that the current runtime does not provide.
Coverage is static evidence only; it is never presented as runtime proof.
"""
from __future__ import annotations

import re

CAPABILITY_REGISTRY = {
    "world": {
        "label": "World and terrain", "support": "native",
        "request_terms": ("mundo", "world", "mapa", "map", "ambiente", "environment", "floresta", "forest", "terreno", "terrain"),
        "action_groups": ({"create_terrain", "create_environment"},),
        "api_groups": (),
        "note": "Terrain and environment actions are available in the native plan pipeline.",
    },
    "structures": {
        "label": "Structures and construction", "support": "native",
        "request_terms": ("casa", "house", "constru", "build", "base", "abrigo", "shelter", "ponte", "bridge", "vila", "village"),
        "action_groups": ({"create_composite", "create_prefab", "create_settlement"},),
        "api_groups": (),
        "note": "Blueprint, prefab, and settlement actions are expanded into editable entities.",
    },
    "player": {
        "label": "Player character", "support": "native",
        "request_terms": ("jogador", "player", "personagem", "character", "protagonista"),
        "action_groups": ({"create_entity"}, {"create_primitive", "set_mesh"}),
        "api_groups": (),
        "note": "Entity, mesh, transform, physics, and Lua controller actions can compose a player.",
    },
    "camera": {
        "label": "Camera", "support": "native",
        "request_terms": ("camera", "câmera", "terceira pessoa", "primeira pessoa", "third person", "first person"),
        "action_groups": ({"set_camera"},),
        "api_groups": (),
        "note": "Camera configuration is native; follow/orbit behavior is authored in Lua.",
    },
    "physics": {
        "label": "Physics and collision", "support": "native",
        "request_terms": ("fisica", "física", "physics", "colis", "collision", "gravidade", "gravity", "pulo", "jump"),
        "action_groups": ({"set_physics"},),
        "api_groups": (),
        "note": "Rigid-body and character movement configuration is available.",
    },
    "gameplay": {
        "label": "Gameplay logic", "support": "native",
        "request_terms": ("gameplay", "movimento", "movement", "controle", "controller", "mecânica", "mechanic", "script", "lua"),
        "action_groups": ({"create_lua_script", "attach_lua_script", "update_lua_script"},),
        "api_groups": (),
        "note": "Lua scripts can implement gameplay using the documented sandbox APIs.",
    },
    "lighting": {
        "label": "Lighting", "support": "native",
        "request_terms": ("luz", "ilumina", "light", "lighting"),
        "action_groups": ({"set_directional_light"},),
        "api_groups": (),
        "note": "Directional-light configuration is supported.",
    },
    "assets": {
        "label": "Models and materials", "support": "native",
        "request_terms": ("modelo", "model", "textura", "texture", "malha", "mesh", "asset"),
        "action_groups": ({"set_mesh", "create_primitive", "set_material"},),
        "api_groups": (),
        "note": "OBJ meshes, generated primitives, and material configuration are supported.",
    },
    "combat": {
        "label": "Health and combat", "support": "lua_composition",
        "request_terms": ("combate", "luta", "ataque", "atacar", "dano", "arma", "armas", "combat", "weapon", "damage"),
        "action_groups": ({"set_health"}, {"create_lua_script", "attach_lua_script", "update_lua_script"}),
        "api_groups": (r"entity\.(?:damage_entity|damage)\s*\(",),
        "note": "Health components and damage APIs can be composed in Lua; weapon systems and advanced combat are not native features.",
    },
    "inventory": {
        "label": "Inventory", "support": "lua_composition",
        "request_terms": ("inventário", "inventario", "inventory", "itens", "item", "equipamento", "equipment"),
        "action_groups": ({"create_lua_script", "attach_lua_script", "update_lua_script"},),
        "api_groups": (r"entity\.(?:add_item|add_item_to|get_item_count|remove_item)\s*\(",),
        "note": "Inventory components can be created and manipulated through Lua item APIs.",
    },
    "gathering": {
        "label": "Gathering and resources", "support": "lua_composition",
        "request_terms": ("coleta", "coletar", "coletável", "coletavel", "colheita", "colher", "recursos", "recurso", "madeira", "minério", "minerio", "mineração", "mineracao", "minerar", "gathering", "gather", "mining", "resource"),
        "action_groups": ({"set_interactable"}, {"create_lua_script", "attach_lua_script", "update_lua_script"}),
        "api_groups": (r"function\s+OnInteract\s*\(", r"entity\.add_item_to\s*\("),
        "note": "Interactable components and item-transfer callbacks can implement resource harvesting.",
    },
    "crafting": {
        "label": "Crafting", "support": "lua_composition",
        "request_terms": ("crafting", "fabricar", "fabricação", "fabricacao", "forja", "forging", "receita", "recipe"),
        "action_groups": ({"create_lua_script", "attach_lua_script", "update_lua_script"},),
        "api_groups": (r"entity\.remove_item\s*\(", r"entity\.add_item\s*\("),
        "note": "Crafting recipes can be implemented with Lua inventory APIs; no native recipe editor exists yet.",
    },
    "progression": {
        "label": "Character progression", "support": "unsupported",
        "request_terms": ("progressão", "progressao", "experiência", "experiencia", "experience", "skill tree", "level", "nível", "nivel"),
        "action_groups": (), "api_groups": (),
        "note": "No native progression, XP, skill-tree, or level system is implemented.",
    },
    "enemy_ai": {
        "label": "Enemy AI", "support": "lua_composition",
        "request_terms": ("ia inimiga", "ia dos inimigos", "inteligência inimiga", "inteligencia inimiga", "enemy ai", "enemy", "enemies", "inimigo", "inimigos", "boss"),
        "action_groups": ({"set_health"}, {"set_physics"}, {"create_lua_script", "attach_lua_script", "update_lua_script"}),
        "api_groups": (r"entity\.find_nearest_health_entity\s*\(", r"entity\.damage_entity\s*\(", r"physics\.move_character\s*\("),
        "note": "Basic chase and attack behavior can be scripted; advanced navigation, boss phases, and behavior trees are not implemented.",
    },
    "npc_ai": {
        "label": "NPC behavior", "support": "partial",
        "request_terms": ("npc", "personagem não jogável", "personagem nao jogavel", "rotina de npc", "npc routine"),
        "action_groups": ({"create_lua_script", "attach_lua_script", "update_lua_script"},),
        "api_groups": (),
        "note": "Lua callbacks can implement simple interactions; schedules, navigation, dialogue graphs, and persistent routines are not implemented.",
    },
    "persistence": {
        "label": "Player save data", "support": "unsupported",
        "request_terms": ("salvar progresso", "salvar partida", "carregar partida", "persistência do jogador", "persistencia do jogador", "player save", "save game", "savegame", "save/load", "load game", "save slot", "game save"),
        "action_groups": (), "api_groups": (),
        "note": "Project and scene persistence exists, but player save slots and runtime save/load APIs are not implemented.",
    },
    "multiplayer": {
        "label": "Multiplayer networking", "support": "unsupported",
        "request_terms": ("multiplayer", "multijogador", "co-op", "coop", "network", "rede", "servidor", "server"),
        "action_groups": (), "api_groups": (),
        "note": "Networking, authoritative servers, replication, and multiplayer sessions are not implemented.",
    },
    "audio": {
        "label": "Audio", "support": "unsupported",
        "request_terms": ("áudio", "audio", "som", "sound", "música", "musica"),
        "action_groups": (), "api_groups": (),
        "note": "There is no production audio playback or spatial-audio runtime integration yet.",
    },
    "animation": {
        "label": "Animation", "support": "unsupported",
        "request_terms": ("animação", "animacao", "animações", "animacoes", "animation", "animar", "skeleton", "rigging"),
        "action_groups": (), "api_groups": (),
        "note": "Skeletal animation, rigging, animation clips, and blend systems are not implemented.",
    },
    "navigation": {
        "label": "Navigation and pathfinding", "support": "unsupported",
        "request_terms": ("navegação", "navegacao", "navigation", "navmesh", "pathfinding"),
        "action_groups": (), "api_groups": (),
        "note": "There is no navigation mesh or pathfinding service; movement helpers alone do not prove navigation support.",
    },
}


def _mask_lua_comments_and_strings(source: str) -> str:
    """Replace Lua comments and string literals with spaces, preserving newlines.

    Capability evidence must come from executable-looking Lua tokens, not from
    comments, documentation strings, or quoted text embedded in a script.
    """
    chars = list(source)
    length = len(chars)
    index = 0

    def mask(start: int, end: int) -> None:
        for position in range(start, min(end, length)):
            if chars[position] != "\\n":
                chars[position] = " "

    def long_bracket_end(start: int) -> tuple[int, int] | None:
        if start >= length or chars[start] != "[":
            return None
        cursor = start + 1
        while cursor < length and chars[cursor] == "=":
            cursor += 1
        if cursor < length and chars[cursor] == "[":
            return cursor - start - 1, cursor + 1
        return None

    while index < length:
        current = chars[index]
        if current in {"'", '"'}:
            quote = current
            end = index + 1
            while end < length:
                if chars[end] == "\\\\":
                    end += 2
                    continue
                if chars[end] == quote:
                    end += 1
                    break
                end += 1
            mask(index, end)
            index = end
            continue

        if current == "-" and index + 1 < length and chars[index + 1] == "-":
            bracket = long_bracket_end(index + 2)
            if bracket:
                equals, body_start = bracket
                closing = "]" + ("=" * equals) + "]"
                close_start = source.find(closing, body_start)
                end = length if close_start < 0 else close_start + len(closing)
            else:
                newline = source.find("\\n", index + 2)
                end = length if newline < 0 else newline
            mask(index, end)
            index = end
            continue

        bracket = long_bracket_end(index)
        if bracket:
            equals, body_start = bracket
            closing = "]" + ("=" * equals) + "]"
            close_start = source.find(closing, body_start)
            end = length if close_start < 0 else close_start + len(closing)
            mask(index, end)
            index = end
            continue

        index += 1

    return "".join(chars)


def capability_catalog() -> dict:
    """Return the public, machine-readable capability contract."""
    return {
        "version": 1,
        "evidence_policy": "Static action and inline-Lua evidence only; this is not runtime proof.",
        "capabilities": [
            {
                "domain": domain,
                "label": spec["label"],
                "support": spec["support"],
                "required_action_groups": [sorted(group) for group in spec["action_groups"]],
                "required_lua_api_patterns": list(spec["api_groups"]),
                "note": spec["note"],
            }
            for domain, spec in CAPABILITY_REGISTRY.items()
        ],
    }


def build_task_decomposition_report(instruction: str, files: list[dict],
                                    actions: list[dict]) -> dict:
    """Compare requested domains against actual plan evidence and runtime capability."""
    request = str(instruction or "").casefold()
    action_types = [item.get("type") for item in actions if isinstance(item, dict)]
    script_sources = []
    gathering_scripts_by_entity: dict[str, list[str]] = {}
    gathering_interactable_entities = {
        action["entity_id"].casefold()
        for action in actions
        if isinstance(action, dict)
        and action.get("type") == "set_interactable"
        and isinstance(action.get("entity_id"), str)
        and action["entity_id"].strip()
    }
    for action in actions:
        if not isinstance(action, dict):
            continue
        if action.get("type") in {"create_lua_script", "update_lua_script"}:
            source = action.get("script_content")
            if isinstance(source, str):
                script_sources.append(source)
                entity_id = action.get("entity_id")
                if isinstance(entity_id, str) and entity_id.strip():
                    gathering_scripts_by_entity.setdefault(entity_id.casefold(), []).append(source)
    for item in files:
        if isinstance(item, dict) and item.get("category") == "script":
            source = item.get("content")
            if isinstance(source, str):
                script_sources.append(source)
    script_source = "\n".join(script_sources)

    file_evidence = []
    for item in files:
        if not isinstance(item, dict):
            continue
        summary = item.get("scene_summary")
        evidence = str(item.get("path", "")) + " " + str(item.get("content", ""))
        if isinstance(summary, dict):
            evidence += " " + str(summary.get("entities", []))
        file_evidence.append((str(item.get("path", "")), evidence.casefold()))

    domains = []
    for domain, spec in CAPABILITY_REGISTRY.items():
        if not any(term in request for term in spec["request_terms"]):
            continue
        action_evidence = [
            any(action_type in group for action_type in action_types)
            for group in spec["action_groups"]
        ]
        executable_script_source = _mask_lua_comments_and_strings(script_source)
        api_evidence = [
            bool(re.search(pattern, executable_script_source, re.IGNORECASE))
            for pattern in spec["api_groups"]
        ]
        if domain == "gathering":
            linked_sources = [
                source
                for entity_id in gathering_interactable_entities
                for source in gathering_scripts_by_entity.get(entity_id, [])
            ]
            linked = bool(linked_sources)
            action_evidence = [bool(gathering_interactable_entities), bool(linked_sources)]
            api_evidence = [
                any(
                    all(
                        re.search(pattern, _mask_lua_comments_and_strings(source), re.IGNORECASE)
                        for pattern in spec["api_groups"]
                    )
                    for source in linked_sources
                )
            ] if spec["api_groups"] else []
        evidence_paths = [
            path for path, evidence in file_evidence
            if any(term in evidence for term in spec["request_terms"])
        ][:12]
        if spec["support"] == "unsupported":
            status = "unsupported"
        elif spec["support"] == "partial":
            status = "partial"
        elif spec["action_groups"] and all(action_evidence) and all(api_evidence):
            status = "planned"
        elif any(action_evidence) or any(api_evidence):
            status = "partial"
        elif spec["support"] == "lua_composition":
            status = "scriptable"
        elif evidence_paths:
            status = "existing_evidence"
        else:
            status = "missing"
        domains.append({
            "domain": domain,
            "action_indices": [index for index, action in enumerate(actions)
                              if isinstance(action, dict) and action.get("type") in {
                                  action_type for group in spec["action_groups"] for action_type in group
                              }],
            "label": spec["label"],
            "support": spec["support"],
            "status": status,
            "evidence_paths": evidence_paths,
            "action_types": sorted({
                action_type for action_type in action_types
                if any(action_type in group for group in spec["action_groups"])
            }),
            "note": spec["note"] if status in {"unsupported", "partial", "scriptable"} else (
                "Required plan actions and inline Lua API patterns are present; runtime behavior still needs execution."
                if status == "planned" else
                "Related project evidence exists, but this plan adds no action for this domain."
                if status == "existing_evidence" else
                "No matching project evidence or proposed action was found."
            ),
        })

    counts = {
        status: sum(item["status"] == status for item in domains)
        for status in ("planned", "existing_evidence", "partial", "scriptable", "missing", "unsupported")
    }
    needs_review = any(item["status"] in {"partial", "scriptable", "missing", "unsupported"} for item in domains)
    return {
        "status": "review_required" if needs_review else "covered",
        "requested_domain_count": len(domains),
        "planned_domain_count": counts["planned"],
        "existing_evidence_domain_count": counts["existing_evidence"],
        "partial_domain_count": counts["partial"],
        "scriptable_domain_count": counts["scriptable"],
        "missing_domain_count": counts["missing"],
        "unsupported_domain_count": counts["unsupported"],
        "domains": domains,
        "analysis_mode": "capability_registry_action_and_lua_evidence",
        "note": "Static coverage only. Inline Lua patterns do not prove correctness; unsupported means the runtime has no implemented capability for the requested domain.",
    }
