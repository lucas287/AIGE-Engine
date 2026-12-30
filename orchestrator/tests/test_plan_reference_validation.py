import pytest

from app.main import PlannedAction, validate_plan_reference_order


def test_plan_rejects_reference_to_entity_created_later():
    actions = [
        PlannedAction(type="set_transform", entity_id="Player"),
        PlannedAction(type="create_entity", name="Player"),
    ]

    with pytest.raises(ValueError, match="before it is created"):
        validate_plan_reference_order(actions)


def test_plan_rejects_duplicate_entity_names():
    actions = [
        PlannedAction(type="create_entity", name="Player"),
        PlannedAction(type="create_terrain", name="Player"),
    ]

    with pytest.raises(ValueError, match="duplicate entity name"):
        validate_plan_reference_order(actions)


def test_plan_rejects_regular_entity_used_as_terrain():
    actions = [
        PlannedAction(type="create_entity", name="Ground"),
        PlannedAction(type="create_prefab", terrain_entity_id="Ground"),
    ]

    with pytest.raises(ValueError, match="creates it as a regular entity"):
        validate_plan_reference_order(actions)


def test_plan_rejects_terrain_reference_before_terrain_creation():
    actions = [
        PlannedAction(type="create_prefab", terrain_entity_id="Terrain"),
        PlannedAction(type="create_terrain", name="Terrain"),
    ]

    with pytest.raises(ValueError, match="before it is created"):
        validate_plan_reference_order(actions)


def test_plan_accepts_prior_entities_and_existing_scene_references():
    actions = [
        PlannedAction(type="create_entity", name="Player"),
        PlannedAction(type="set_transform", entity_id="Player"),
        PlannedAction(type="set_transform", entity_id="ExistingSceneEntity"),
    ]

    validate_plan_reference_order(actions)


def test_plan_accepts_terrain_created_before_its_consumer():
    actions = [
        PlannedAction(type="create_terrain", name="Terrain"),
        PlannedAction(type="create_prefab", terrain_entity_id="Terrain"),
    ]

    validate_plan_reference_order(actions)
