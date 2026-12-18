from app import providers


def test_mock_playable_prototype_is_a_complete_bounded_vertical_slice():
    actions = providers.generate_actions(
        "Create a playable third-person prototype", [], provider="mock"
    )

    assert len(actions) <= 100
    assert actions[0] == {"type": "create_scene", "name": "Prototipo_Jogavel"}

    def matching(action_type, entity_id=None):
        return [
            action for action in actions
            if action["type"] == action_type
            and (entity_id is None or action.get("entity_id") == entity_id)
        ]

    assert matching("create_primitive", "Floor")[0]["primitive"] == "plane"
    floor_physics = matching("set_physics", "Floor")[0]
    assert floor_physics["is_static"] is True
    assert floor_physics["use_gravity"] is False

    assert matching("create_primitive", "Player")[0]["primitive"] == "cube"
    player_physics = matching("set_physics", "Player")[0]
    assert player_physics["is_static"] is False
    assert player_physics["use_gravity"] is True

    player_controller = matching("create_lua_script", "Player")[0]
    assert player_controller["script_path"].startswith("Scripts/")
    assert "physics.move_character" in player_controller["script_content"]
    assert "physics.jump" in player_controller["script_content"]
    assert "input.is_action_down" in player_controller["script_content"]

    camera = matching("set_camera", "Main Camera")[0]
    assert camera["primary"] is True
    camera_controller = matching("create_lua_script", "Main Camera")[0]
    assert "local PLAYER_NAME='Player'" in camera_controller["script_content"]
    assert "entity.get_position_by_name(PLAYER_NAME)" in camera_controller["script_content"]
    assert "input.get_mouse_delta()" in camera_controller["script_content"]

    assert matching("set_directional_light", "Directional Light")
