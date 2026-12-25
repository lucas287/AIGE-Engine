#include "aige/scripting/LuaRuntime.hpp"
#include "aige/scene/Scene.hpp"
#include "aige/physics/PhysicsWorld.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

namespace {
int failures = 0;

void check(bool condition, const char* description) {
    if (condition) {
        std::cout << "[PASS] " << description << '\n';
    } else {
        std::cerr << "[FAIL] " << description << '\n';
        ++failures;
    }
}
}

int main() {
    aige::LuaRuntime runtime;
    check(!runtime.isInitialized(), "runtime starts uninitialized");
    check(!runtime.executeString("return 1"), "reject execution before initialization");
    check(runtime.initialize(), "initialize Lua runtime");
    check(runtime.isInitialized(), "runtime reports initialized state");
    check(runtime.initialize(), "initialization is idempotent");
    check(runtime.validateSource("validation_side_effect = true\nfunction OnStart() end\nfunction OnUpdate(dt) end", "valid-project-script"),
          "validate Lua syntax without executing the script");
    check(runtime.executeString("assert(validation_side_effect == nil)"),
          "Lua validation does not execute source or mutate runtime globals");
    check(!runtime.validateSource("function OnStart(", "invalid-project-script"),
          "reject invalid Lua syntax");
    check(!runtime.lastError().empty(), "expose Lua syntax validation error");
    check(runtime.executeString("assert(true)"),
          "syntax validation leaves the runtime stack usable");
    check(runtime.executeString("assert(type(input) == 'table' and type(input.is_key_down) == 'function')"),
          "register gameplay input API");
    check(runtime.executeString("assert(type(input.is_action_down) == 'function' and type(input.was_action_pressed) == 'function' and type(input.was_action_released) == 'function' and type(input.bind_action) == 'function' and type(input.clear_action) == 'function')"),
          "register configurable gameplay action API");
    runtime.setKeyDown("W", true);
    check(runtime.executeString("assert(input.is_action_down('move_forward'))"),
          "default movement action maps to W");
    runtime.setKeyDown("W", false);
    runtime.setKeyDown("Space", true);
    check(runtime.executeString("assert(input.is_action_down('jump') and input.was_action_pressed('jump'))"),
          "default jump action reports held and pressed states");
    runtime.endInputFrame();
    check(runtime.executeString("assert(input.is_action_down('jump') and not input.was_action_pressed('jump'))"),
          "action press transition lasts one frame");
    runtime.setKeyDown("Space", false);
    check(runtime.executeString("assert(input.was_action_released('jump'))"),
          "action release transition is detected");
    runtime.endInputFrame();
    runtime.setKeyDown("E", true);
    check(runtime.executeString("assert(input.is_action_down('interact') and input.was_action_pressed('interact'))"),
          "default interaction action maps to E and reports its press");
    runtime.endInputFrame();
    check(runtime.executeString("assert(input.is_action_down('interact') and not input.was_action_pressed('interact'))"),
          "interaction press transition lasts one frame while E remains held");
    runtime.setKeyDown("E", false);
    check(runtime.executeString("assert(not input.is_action_down('interact') and input.was_action_released('interact'))"),
          "default interaction action reports E release");
    runtime.endInputFrame();
    check(runtime.executeString("input.clear_action('jump'); input.bind_action('jump', 'j')"),
          "rebind jump action to a custom key");
    runtime.setKeyDown("J", true);
    check(runtime.executeString("assert(input.is_action_down('jump') and input.was_action_pressed('jump'))"),
          "custom key binding drives gameplay action");
    runtime.setKeyDown("J", false);
    runtime.endInputFrame();
    check(runtime.executeString("input.clear_action('attack'); input.bind_action('attack', 'mouse:right')"),
          "bind gameplay action to a mouse button");
    runtime.setMouseButtonDown("Right", true);
    check(runtime.executeString("assert(input.is_action_down('attack') and input.was_action_pressed('attack'))"),
          "mouse binding drives gameplay action");
    runtime.setMouseButtonDown("Right", false);
    runtime.endInputFrame();
    runtime.setKeyDown("W", true);
    check(runtime.executeString("assert(input.is_key_down('w') and input.is_key_down('W'))"),
          "Lua detects a pressed key case-insensitively");
    runtime.setKeyDown("W", false);
    check(runtime.executeString("assert(not input.is_key_down('w'))"),
          "Lua detects a released key");
    runtime.setKeyDown("Left Shift", true);
    check(runtime.executeString("assert(input.is_key_down('leftshift'))"),
          "normalize named keys from SDL");
    runtime.clearInputKeys();
    check(runtime.executeString("assert(not input.is_key_down('leftshift'))"),
          "clear pressed keys when input focus is lost");
    check(runtime.executeString("assert(type(input.is_mouse_button_down) == 'function' and type(input.get_mouse_position) == 'function')"),
          "register gameplay mouse input API");
    runtime.setMouseButtonDown("Left", true);
    check(runtime.executeString("assert(input.is_mouse_button_down('left') and input.is_mouse_button_down('LEFT'))"),
          "Lua detects a pressed mouse button case-insensitively");
    runtime.setMouseButtonDown("Left", false);
    check(runtime.executeString("assert(not input.is_mouse_button_down('left'))"),
          "Lua detects a released mouse button");
    check(runtime.executeString("assert(type(input.get_mouse_delta) == 'function')"),
          "register per-frame relative mouse movement API");
    runtime.setMousePosition(123.5f, 45.25f);
    check(runtime.executeString("local x, y = input.get_mouse_position(); assert(math.abs(x - 123.5) < 0.001 and math.abs(y - 45.25) < 0.001)"),
          "Lua receives mouse position");
    runtime.addMouseDelta(12.5f, -8.25f);
    check(runtime.executeString("local dx, dy = input.get_mouse_delta(); assert(math.abs(dx - 12.5) < 0.001 and math.abs(dy + 8.25) < 0.001)"),
          "Lua receives accumulated relative mouse movement");
    runtime.addMouseDelta(std::numeric_limits<float>::infinity(), 1.0f);
    check(runtime.executeString("local dx, dy = input.get_mouse_delta(); assert(math.abs(dx - 12.5) < 0.001 and math.abs(dy + 8.25) < 0.001)"),
          "ignore non-finite relative mouse movement");
    runtime.endInputFrame();
    check(runtime.executeString("local dx, dy = input.get_mouse_delta(); assert(dx == 0 and dy == 0)"),
          "relative mouse movement resets after one input frame");
    runtime.addMouseDelta(3.0f, 4.0f);
    runtime.clearInputKeys();
    check(runtime.executeString("local dx, dy = input.get_mouse_delta(); assert(dx == 0 and dy == 0)"),
          "clear relative mouse movement when window loses focus");
    runtime.setMousePosition(std::numeric_limits<float>::infinity(), 10.0f);
    check(runtime.executeString("local x, y = input.get_mouse_position(); assert(math.abs(x - 123.5) < 0.001 and math.abs(y - 45.25) < 0.001)"),
          "ignore non-finite mouse coordinates");
    runtime.setMouseButtonDown("Right", true);
    runtime.clearInputKeys();
    check(runtime.executeString("assert(not input.is_mouse_button_down('right'))"),
          "clear mouse buttons when input focus is lost");

    check(runtime.executeString("assert(type(input.was_key_pressed) == 'function' and type(input.was_key_released) == 'function' and type(input.was_mouse_button_pressed) == 'function' and type(input.was_mouse_button_released) == 'function')"),
          "register one-frame input transition API");
    runtime.setKeyDown("Space", true);
    runtime.setKeyDown("Space", true);
    check(runtime.executeString("assert(input.is_key_down('space') and input.was_key_pressed('space') and not input.was_key_released('space'))"),
          "detect a key press once despite repeated key-down events");
    runtime.endInputFrame();
    check(runtime.executeString("assert(input.is_key_down('space') and not input.was_key_pressed('space'))"),
          "key press transition lasts one input frame");
    runtime.setKeyDown("Space", false);
    check(runtime.executeString("assert(not input.is_key_down('space') and input.was_key_released('space'))"),
          "detect key release for one frame");
    runtime.endInputFrame();
    runtime.setMouseButtonDown("Right", true);
    check(runtime.executeString("assert(input.was_mouse_button_pressed('right'))"),
          "detect mouse button press");
    runtime.endInputFrame();
    runtime.setMouseButtonDown("Right", false);
    check(runtime.executeString("assert(input.was_mouse_button_released('right'))"),
          "detect mouse button release");
    runtime.endInputFrame();
    check(runtime.executeString("assert(not input.was_mouse_button_released('right'))"),
          "mouse release transition lasts one input frame");

    aige::Scene lookupScene;
    const auto lookupPlayer = lookupScene.createEntity("Player");
    const auto lookupCamera = lookupScene.createEntity("Camera");
    if (auto* transform = lookupScene.transform(lookupPlayer))
        transform->value.position = {3.0f, 4.0f, 5.0f};
    check(lookupScene.setMesh(lookupPlayer, "Models/player.obj"),
          "assign mesh for Lua visibility test");
    aige::LuaRuntime lookupRuntime;
    check(lookupRuntime.initialize() && lookupRuntime.bindEntity(lookupScene, lookupCamera),
          "bind a Lua camera script to its own entity");
    aige::HealthComponent testHealth{40.0f, 100.0f};
    const auto combatTarget = lookupScene.createEntity("Training Dummy");
    check(lookupScene.setHealth(combatTarget, {100.0f, 100.0f}), "attach health to combat target");
    check(lookupScene.setHealth(lookupPlayer, testHealth), "attach health to Lua gameplay test player");
    aige::LuaRuntime healthRuntime;
    check(healthRuntime.initialize() && healthRuntime.bindEntity(lookupScene, lookupPlayer),
          "bind Lua health API to the player entity");
    check(healthRuntime.executeString(
        "assert(type(entity.set_rotation_by_name) == 'function'); "
        "assert(entity.set_rotation_by_name('Player', 0.1, 0.5, 0.0)); "
        "assert(not entity.set_rotation_by_name('Missing', 0.0, 0.0, 0.0))"),
        "Lua can safely set a uniquely named entity rotation");
    check(healthRuntime.executeString(
        "assert(type(entity.set_mesh_visible) == 'function'); "
        "assert(entity.set_mesh_visible(false)); "
        "assert(entity.set_mesh_visible(true)); "
        "assert(entity.set_mesh_visible('Player', false)); "
        "assert(entity.set_mesh_visible('Player', true))"),
        "Lua toggles bound and named entity mesh visibility");
    check(healthRuntime.executeString(
        "assert(type(entity.get_health) == 'function' and type(entity.get_max_health) == 'function' and type(entity.damage) == 'function' and type(entity.heal) == 'function'); "
        "assert(entity.get_health() == 40 and entity.get_max_health() == 100); "
        "assert(entity.damage(15) == 15 and entity.get_health() == 25); "
        "assert(entity.damage(100) == 25 and entity.get_health() == 0); "
        "assert(entity.heal(30) == 30 and entity.get_health() == 30); "
        "assert(entity.heal(100) == 70 and entity.get_health() == 100); "
        "assert(entity.heal(10) == 0 and entity.damage(-1) == 0 and entity.heal(0/0) == 0)"),
        "Lua health API applies bounded damage and healing and rejects invalid amounts");
    const std::string combatScript =
        "assert(type(entity.damage_entity) == 'function'); "
        "assert(entity.damage_entity(" + std::to_string(combatTarget) + ", 30) == 30); "
        "assert(entity.damage_entity(" + std::to_string(combatTarget) + ", 200) == 70); "
        "assert(entity.damage_entity(" + std::to_string(combatTarget) + ", 10) == 0); "
        "assert(entity.damage_entity(" + std::to_string(combatTarget) + ", -1) == 0); "
        "assert(entity.damage_entity(" + std::to_string(lookupPlayer) + ", 20) == 0); "
        "assert(entity.damage_entity(999999, 20) == 0)";
    check(healthRuntime.executeString(combatScript),
        "Lua combat API damages another entity, clamps at zero, and rejects invalid targets or amounts");
    check(std::abs(lookupScene.health(combatTarget)->current) < 0.001f,
          "cross-entity combat damage updates target health in the scene");
    check(std::abs(lookupScene.health(lookupPlayer)->current - 100.0f) < 0.001f,
          "Lua health changes update persistent scene component");
    check(lookupRuntime.executeString(
        "assert(type(entity.add_item) == 'function' and type(entity.add_item_to) == 'function' and type(entity.get_item_count) == 'function')"),
        "register gameplay inventory API including cross-entity pickup transfer");
    check(lookupRuntime.executeString("assert(entity.add_item_to(1, 'wood', 4))"),
        "transfer a collected resource to the interacting player");
    check(lookupScene.inventory(lookupPlayer) &&
          lookupScene.inventory(lookupPlayer)->stacks.size() == 1 &&
          lookupScene.inventory(lookupPlayer)->stacks[0].itemId == "wood" &&
          lookupScene.inventory(lookupPlayer)->stacks[0].quantity == 4,
        "store collected resources on the player inventory, not the pickup entity");
    check(lookupRuntime.executeString(
        "assert(entity.add_item_to(999999, 'wood', 1) == false); "
        "assert(entity.add_item_to(1, '../bad', 1) == false)"),
        "reject missing targets and invalid item IDs during pickup transfer");
    check(lookupRuntime.executeString(
        "assert(entity.add_item('wood', 3)); assert(entity.get_item_count('wood') == 3); "
        "assert(entity.add_item('wood', 2)); assert(entity.get_item_count('wood') == 5); "
        "assert(entity.get_item_count('stone') == 0)"),
        "Lua can add item stacks and query inventory counts");
    check(lookupRuntime.executeString("assert(entity.add_item('wood', 0) == false)"),
        "reject non-positive Lua inventory additions without raising a script error");
    check(lookupRuntime.executeString("assert(entity.add_item('../invalid', 1) == false)"),
        "reject invalid Lua inventory item identifiers");
    check(lookupRuntime.executeString(
        "assert(type(entity.remove_item) == 'function'); "
        "assert(entity.remove_item('wood', 2)); "
        "assert(entity.get_item_count('wood') == 3)"),
        "Lua can consume part of an inventory stack");
    check(lookupRuntime.executeString(
        "assert(entity.remove_item('wood', 3)); "
        "assert(entity.get_item_count('wood') == 0)"),
        "consuming the final items removes the empty stack");
    check(lookupRuntime.executeString(
        "assert(entity.remove_item('wood', 1) == false); "
        "assert(entity.remove_item('wood', 0) == false)"),
        "reject consuming unavailable or non-positive item quantities");

    check(lookupRuntime.executeString(
        "assert(type(entity.has_health) == 'function'); assert(entity.has_health() == false); "
        "assert(type(entity.get_name) == 'function'); assert(entity.get_name() == 'Camera')"),
        "Lua can read the exact name of its bound entity");
    check(lookupRuntime.executeString(
        "assert(type(entity.get_position_by_name) == 'function'); "
        "local x, y, z = entity.get_position_by_name('Player'); "
        "assert(x == 3 and y == 4 and z == 5)"),
        "Lua can read another entity position by its exact name");
    const auto nearbyItem = lookupScene.createEntity("Stone");
    if (auto* transform = lookupScene.transform(nearbyItem))
        transform->value.position = {6.0f, 4.0f, 5.0f};
    check(lookupScene.setMesh(nearbyItem, "Assets/stone.obj"),
          "mark a nearby scene object as a mesh entity");
    check(lookupRuntime.executeString(
        "local id, name, distance = entity.find_nearest_mesh_entity(2.0); "
        "assert(id == nil and name == nil and distance == nil)"),
        "nearest interaction query ignores objects outside its distance limit");
    if (auto* transform = lookupScene.transform(nearbyItem))
        transform->value.position = {1.0f, 0.0f, 0.0f};
    check(lookupRuntime.executeString(
        "local id, name, distance = entity.find_nearest_mesh_entity(2.0); "
        "assert(id ~= nil and name == 'Stone' and math.abs(distance - 1.0) < 0.001)"),
        "Lua finds the nearest mesh object and receives its stable entity ID and distance");
    check(!lookupRuntime.executeString("entity.find_nearest_mesh_entity(0)"),
          "reject zero interaction distance");
    check(!lookupRuntime.executeString("entity.find_nearest_mesh_entity(0/0)"),
          "reject non-finite interaction distance");
    aige::InteractableComponent chestInteraction;
    chestInteraction.prompt = "Open chest";
    chestInteraction.maxDistance = 2.0f;
    check(lookupScene.setInteractable(nearbyItem, chestInteraction),
          "mark nearby object as interactable");
    aige::LuaRuntime resourceRuntime;
    check(resourceRuntime.initialize() &&
          resourceRuntime.bindEntity(lookupScene, nearbyItem),
          "bind Lua runtime to a harvestable resource entity");
    check(resourceRuntime.executeString(
        "assert(type(entity.set_interactable_enabled) == 'function'); "
        "assert(entity.set_interactable_enabled(false))"),
        "Lua resource scripts can disable their own interaction component");
    check(lookupScene.interactable(nearbyItem) &&
          !lookupScene.interactable(nearbyItem)->enabled,
        "Lua interaction toggle updates the native component");
    check(resourceRuntime.executeString("assert(entity.set_interactable_enabled(true))") &&
          lookupScene.interactable(nearbyItem)->enabled,
        "Lua resource scripts can re-enable their own interaction component");
    if (auto* transform = lookupScene.transform(nearbyItem))
        transform->value.position = {6.0f, 4.0f, 5.0f};
    check(lookupRuntime.executeString(
        "local id, name, distance, prompt = entity.find_nearest_interactable(5.0); "
        "assert(id == nil and name == nil and distance == nil and prompt == nil)"),
        "interactable query respects the object's own maximum distance");
    if (auto* transform = lookupScene.transform(nearbyItem))
        transform->value.position = {1.0f, 0.0f, 0.0f};
    check(lookupRuntime.executeString(
        "local id, name, distance, prompt = entity.find_nearest_interactable(5.0); "
        "assert(id ~= nil and name == 'Stone' and math.abs(distance - 1.0) < 0.001 and prompt == 'Open chest')"),
        "Lua finds the nearest enabled interactable and receives its prompt");
    chestInteraction.enabled = false;
    check(lookupScene.setInteractable(nearbyItem, chestInteraction) &&
          lookupRuntime.executeString(
        "local id = entity.find_nearest_interactable(5.0); assert(id == nil)"),
        "disabled interactables are excluded from Lua targeting");
    check(!lookupRuntime.executeString("entity.find_nearest_interactable(0)"),
          "reject zero interactable query distance");

    const auto ambiguousPlayer = lookupScene.createEntity("Player");
    check(!lookupRuntime.executeString("entity.get_position_by_name('Player')"),
          "Lua rejects ambiguous entity names instead of choosing an arbitrary target");
    lookupScene.destroyEntity(ambiguousPlayer);
    check(lookupRuntime.executeString(
        "local x, y, z = entity.get_position_by_name('Player'); "
        "assert(x == 3 and y == 4 and z == 5)"),
        "Lua position lookup recovers after an ambiguous target is removed");

    aige::Scene jumpScene;
    const aige::EntityId jumpFloor = jumpScene.createEntity("Jump Floor");
    const aige::EntityId jumpPlayer = jumpScene.createEntity("Jump Player");
    aige::PhysicsWorld jumpWorld;
    check(jumpWorld.addBoxBody(jumpFloor, {}, aige::RigidBody{1.0f, 0.0f, {}, false, true}) &&
          jumpWorld.addBoxBody(jumpPlayer, {}, aige::RigidBody{}),
          "create physics bodies for Lua jump integration");
    auto* jumpFloorTransform = jumpScene.transform(jumpFloor);
    auto* jumpPlayerTransform = jumpScene.transform(jumpPlayer);
    if (jumpFloorTransform) jumpFloorTransform->value.position.y = 0.0f;
    if (jumpPlayerTransform) jumpPlayerTransform->value.position.y = 1.0f;
    aige::PhysicsComponent floorPhysics;
    floorPhysics.body.isStatic = true;
    aige::PhysicsComponent playerPhysics;
    check(jumpScene.setPhysics(jumpFloor, floorPhysics) &&
          jumpScene.setPhysics(jumpPlayer, playerPhysics),
          "attach persistent physics components to Lua jump test entities");
    aige::LuaRuntime jumpRuntime;
    check(jumpRuntime.initialize() && jumpRuntime.bindEntity(jumpScene, jumpPlayer),
          "initialize Lua runtime for physics-backed player");
    jumpRuntime.bindPhysicsWorld(jumpWorld);
    check(jumpRuntime.executeString("assert(physics.is_grounded()); assert(physics.jump(7.0))"),
          "Lua detects ground contact and triggers a jump");
    const aige::PhysicsComponent* jumpedPhysics = jumpScene.physics(jumpPlayer);
    check(jumpedPhysics && std::abs(jumpedPhysics->body.velocity.y - 7.0f) < 0.001f,
          "Lua jump persists upward velocity into the scene component");
    check(jumpRuntime.executeString("assert(not physics.jump(7.0))"),
          "Lua cannot trigger a second jump while rising");

    aige::Scene movementScene;
    const aige::EntityId player = movementScene.createEntity("Player");
    aige::LuaRuntime movementRuntime;
    aige::PhysicsWorld movementWorld({0.0f, 0.0f, 0.0f});
    aige::RigidBody movementBody;
    movementBody.useGravity = false;
    check(movementWorld.addBoxBody(player, {}, movementBody),
          "register player body for collision-aware Lua movement");
    check(movementRuntime.initialize() && movementRuntime.bindEntity(movementScene, player),
          "initialize and bind a player movement script");
    movementRuntime.bindPhysicsWorld(movementWorld);
    check(movementRuntime.executeString("assert(type(physics.move_character) == 'function')"),
          "register collision-aware character movement in Lua physics API");
    const auto movementScriptPath = std::filesystem::path(AIGE_SOURCE_DIR) /
        "engine/scripts/character_controller.lua";
    check(movementRuntime.executeFile(movementScriptPath.string()),
          "load the actual reusable player movement controller from the repository");
    check(movementRuntime.callFunction("OnStart"),
          "run the player movement controller startup callback");

    movementRuntime.setKeyDown("W", true);
    check(movementRuntime.callFunction("OnUpdate", 0.1f),
          "update player movement while a direction is held");
    auto* playerTransform = movementScene.transform(player);
    check(playerTransform && std::abs(playerTransform->value.position.z + 0.5f) < 0.001f,
          "walk forward at the configured speed");
    movementRuntime.setKeyDown("D", true);
    check(movementRuntime.callFunction("OnUpdate", 0.1f),
          "update diagonal player movement");
    check(playerTransform && std::abs(playerTransform->value.position.x - 0.353553f) < 0.002f &&
          std::abs(playerTransform->value.position.z + 0.853553f) < 0.002f,
          "normalize diagonal movement to prevent speed boost");
    movementRuntime.setKeyDown("Left Shift", true);
    check(movementRuntime.callFunction("OnUpdate", 0.1f),
          "update sprint movement");
    check(playerTransform && std::abs(playerTransform->value.position.x - 0.919239f) < 0.003f &&
          std::abs(playerTransform->value.position.z + 1.419239f) < 0.003f,
          "apply sprint speed without changing diagonal normalization");
    movementRuntime.setKeyDown("W", false);
    movementRuntime.setKeyDown("D", false);
    movementRuntime.setKeyDown("Left Shift", false);

    auto* rotatedTransform = movementScene.transform(player);
    if (rotatedTransform) rotatedTransform->value.rotationEuler.y = 1.57079632679f;
    movementRuntime.setKeyDown("W", true);
    const float beforeRotatedX = rotatedTransform ? rotatedTransform->value.position.x : 0.0f;
    const float beforeRotatedZ = rotatedTransform ? rotatedTransform->value.position.z : 0.0f;
    check(movementRuntime.callFunction("OnUpdate", 0.1f),
          "update movement relative to player facing direction");
    check(rotatedTransform && std::abs(rotatedTransform->value.position.x - (beforeRotatedX - 0.5f)) < 0.002f &&
          std::abs(rotatedTransform->value.position.z - beforeRotatedZ) < 0.002f,
          "rotate forward movement by the player's yaw");
    movementRuntime.setKeyDown("W", false);

    const auto movementWall = movementScene.createEntity("Movement Wall");
    movementScene.transform(movementWall)->value.position = {
        playerTransform->value.position.x + 1.5f,
        playerTransform->value.position.y,
        playerTransform->value.position.z
    };
    aige::RigidBody movementWallBody;
    movementWallBody.isStatic = true;
    movementWallBody.useGravity = false;
    check(movementWorld.addBoxBody(movementWall, {{0.5f, 2.0f, 2.0f}}, movementWallBody),
          "register wall for Lua controller collision test");
    const float beforeWallX = playerTransform->value.position.x;
    check(movementRuntime.executeString("assert(physics.move_character(10.0, 0.0))"),
          "Lua character movement uses physics collision checks");
    check(playerTransform->value.position.x < beforeWallX + 1.001f,
          "Lua movement cannot pass through a wall");

    const float beforeCappedX = rotatedTransform ? rotatedTransform->value.position.x : 0.0f;
    const float beforeCappedZ = rotatedTransform ? rotatedTransform->value.position.z : 0.0f;
    movementRuntime.setKeyDown("W", true);
    check(movementRuntime.callFunction("OnUpdate", 10.0f),
          "update movement with an unusually large frame delta");
    check(rotatedTransform &&
          std::abs(rotatedTransform->value.position.x - (beforeCappedX - 0.5f)) < 0.002f &&
          std::abs(rotatedTransform->value.position.z - beforeCappedZ) < 0.002f,
          "cap large frame deltas to prevent movement spikes");
    const float beforeNegativeX = rotatedTransform ? rotatedTransform->value.position.x : 0.0f;
    const float beforeNegativeZ = rotatedTransform ? rotatedTransform->value.position.z : 0.0f;
    check(movementRuntime.callFunction("OnUpdate", -1.0f),
          "update movement with a negative frame delta");
    check(rotatedTransform &&
          std::abs(rotatedTransform->value.position.x - beforeNegativeX) < 0.001f &&
          std::abs(rotatedTransform->value.position.z - beforeNegativeZ) < 0.001f,
          "ignore negative frame deltas safely");
    movementRuntime.setKeyDown("W", false);

    check(runtime.executeString("AIGE_TEST_VALUE = 42"), "execute valid in-memory script");
    check(runtime.executeString("assert(AIGE_TEST_VALUE == 42)"),
          "preserve Lua globals between script executions");
    check(runtime.executeString("AIGE_STARTS = 0; AIGE_DT = 0; function OnStart() AIGE_STARTS = AIGE_STARTS + 1 end; function OnUpdate(dt) AIGE_DT = dt end"),
          "define lifecycle callbacks");
    check(runtime.callFunction("OnStart"), "invoke OnStart callback");
    check(runtime.callFunction("OnUpdate", 0.125f), "invoke OnUpdate with delta time");
    check(runtime.executeString("assert(AIGE_STARTS == 1 and math.abs(AIGE_DT - 0.125) < 0.0001)"),
          "lifecycle callbacks update Lua state and receive delta time");
    check(runtime.callFunction("MissingOptionalCallback"), "allow optional lifecycle callbacks");
    check(runtime.executeString("function BrokenCallback() error('callback failure') end"),
          "prepare callback failure test");
    check(!runtime.callFunction("BrokenCallback"), "report Lua lifecycle callback errors");
    check(!runtime.executeString("this is not valid Lua", "syntax_error"),
          "report Lua syntax errors");
    check(!runtime.lastError().empty(), "retain useful error after syntax failure");
    check(!runtime.executeString("error('intentional test error')", "runtime_error"),
          "report Lua runtime errors");
    check(runtime.executeString("assert(AIGE_TEST_VALUE == 42)"),
          "runtime remains usable after script errors");
    check(!runtime.executeString(""), "reject empty in-memory scripts");
    check(runtime.executeString("assert(dofile == nil and loadfile == nil and load == nil)"),
          "keep unsafe base-library loaders unavailable");

    const auto scriptPath = std::filesystem::temp_directory_path() / "aige_lua_runtime_test.lua";
    {
        std::ofstream script(scriptPath);
        script << "AIGE_FILE_VALUE = 'loaded from file'\n";
    }
    check(runtime.executeFile(scriptPath.string()), "execute Lua script from file");
    check(runtime.executeString("assert(AIGE_FILE_VALUE == 'loaded from file')"),
          "preserve globals after file execution");
    check(!runtime.executeFile(""), "reject empty script file path");
    check(!runtime.executeFile((scriptPath.string() + ".missing")),
          "report missing Lua script file");
    check(runtime.executeString("assert(AIGE_FILE_VALUE == 'loaded from file')"),
          "runtime remains usable after file load failure");

    std::error_code ec;
    std::filesystem::remove(scriptPath, ec);
    check(!ec, "remove temporary Lua script");

    if (failures != 0) {
        std::cerr << failures << " Lua runtime test(s) failed.\n";
        return 1;
    }
    std::cout << "All Lua runtime tests passed.\n";
    return 0;
}
