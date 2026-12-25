#include "aige/scripting/ScriptSystem.hpp"
#include "aige/scripting/LuaRuntime.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iterator>
#include <vector>
#include "aige/scene/Scene.hpp"
#include "aige/physics/PhysicsWorld.hpp"

#include <cmath>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {
int failures = 0;
void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}
bool writeFile(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path);
    file << content;
    return file.good();
}

void validateProjectLuaScripts() {
    const char* configured = std::getenv("AIGE_PROJECT_ROOT");
    if (!configured || !*configured) return;

    std::error_code error;
    const auto root = std::filesystem::canonical(configured, error);
    if (error || !std::filesystem::is_directory(root, error) || error) {
        std::cerr << "FAIL: configured project root is unavailable: " << configured << '\n';
        ++failures;
        return;
    }

    std::vector<std::filesystem::path> roots;
    for (const auto& candidate : {root / "Assets" / "Scripts", root / "Scripts"}) {
        const auto status = std::filesystem::symlink_status(candidate, error);
        if (error == std::errc::no_such_file_or_directory) { error.clear(); continue; }
        if (error) {
            std::cerr << "FAIL: cannot inspect Lua scripts directory: " << candidate << '\n';
            ++failures; error.clear(); continue;
        }
        if (std::filesystem::is_symlink(status) || !std::filesystem::is_directory(status)) {
            std::cerr << "FAIL: Lua scripts path must be a real directory: " << candidate << '\n';
            ++failures; continue;
        }
        roots.push_back(candidate);
    }

    aige::LuaRuntime validator;
    if (!validator.initialize()) {
        std::cerr << "FAIL: cannot initialize Lua syntax validator: " << validator.lastError() << '\n';
        ++failures;
        return;
    }

    std::size_t checked = 0;
    std::size_t totalBytes = 0;
    for (const auto& scriptsRoot : roots) {
        std::filesystem::recursive_directory_iterator it(scriptsRoot, error), end;
        if (error) {
            std::cerr << "FAIL: cannot scan Lua scripts directory: " << scriptsRoot << '\n';
            ++failures; error.clear(); continue;
        }
        while (it != end) {
            const auto path = it->path();
            const auto status = it->symlink_status(error);
            if (error) {
                std::cerr << "FAIL: cannot inspect project file: " << path << '\n';
                ++failures; error.clear(); it.increment(error); continue;
            }
            if (std::filesystem::is_symlink(status)) {
                std::cerr << "FAIL: symlink is not allowed in Lua scripts tree: " << path << '\n';
                ++failures;
                if (std::filesystem::is_directory(status)) it.disable_recursion_pending();
                it.increment(error);
                if (error) { ++failures; error.clear(); }
                continue;
            }
            if (std::filesystem::is_regular_file(status)) {
                auto extension = path.extension().string();
                std::transform(extension.begin(), extension.end(), extension.begin(),
                    [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                if (extension == ".lua") {
                    if (++checked > 100) {
                        std::cerr << "FAIL: project exceeds the 100 Lua script validation limit.\n";
                        ++failures; break;
                    }
                    const auto size = std::filesystem::file_size(path, error);
                    if (error || size > 256 * 1024 || totalBytes + size > 8 * 1024 * 1024) {
                        std::cerr << "FAIL: Lua script exceeds validation size limits: " << path << '\n';
                        ++failures; error.clear();
                    } else {
                        totalBytes += static_cast<std::size_t>(size);
                        std::ifstream input(path, std::ios::binary);
                        if (!input) {
                            std::cerr << "FAIL: cannot read Lua script: " << path << '\n';
                            ++failures;
                        } else {
                            const std::string source{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
                            if (!validator.validateSource(source, path.string())) {
                                std::cerr << "FAIL: Lua syntax error in " << path << ": " << validator.lastError() << '\n';
                                ++failures;
                            } else {
                                std::cout << "[PASS] project Lua syntax: " << path << '\n';
                            }
                        }
                    }
                }
            }
            it.increment(error);
            if (error) {
                std::cerr << "FAIL: error while scanning Lua scripts: " << error.message() << '\n';
                ++failures; error.clear();
            }
        }
    }
    if (checked == 0) std::cout << "[PASS] no project Lua scripts found.\n";
}
}

int main() {
    const auto root = std::filesystem::temp_directory_path() / "aige_script_system_tests";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root / "Assets", error);

    aige::Scene scene;
    const auto entity = scene.createEntity("Scripted Entity");
    const auto scriptPath = root / "Assets" / "lifecycle.lua";
    writeFile(scriptPath,
        "starts = 0\nupdates = 0\n"
        "function OnStart() starts = starts + 1; entity.set_position(1, 2, 3); entity.set_rotation(0, 0.5, 0); entity.set_scale(2, 2, 2) end\n"
        "function OnUpdate(dt) updates = updates + 1; last_dt = dt; entity.translate(dt, 0, 0) end\n"
        "function OnInteract(interactorId) entity.set_position(interactorId, 2, 3); assert(entity.add_item_to(interactorId, 'wood', 2)) end\n");
    check(scene.setScript(entity, aige::ScriptComponent{"lifecycle.lua", true}),
          "attach valid Lua script");
    check(scene.setInteractable(entity, aige::InteractableComponent{}),
          "mark scripted entity as interactable");
    const auto interactor = scene.createEntity("Interactor");

    const auto secondEntity = scene.createEntity("Second Scripted Entity");
    writeFile(root / "Assets" / "second.lua",
        "function OnStart() entity.set_position(10, 20, 30) end\n"
        "function OnUpdate(dt) entity.translate(0, dt, 0) end\n");
    check(scene.setScript(secondEntity, aige::ScriptComponent{"second.lua", true}),
          "attach second independent Lua script");

    aige::ScriptSystem system;
    std::string validationError;
    check(system.validateSource("function OnStart() end\nfunction OnUpdate(dt) end", validationError),
          "validate a project Lua script without executing it");
    check(validationError.empty(), "clear validation error for valid Lua source");
    check(!system.validateSource("function OnStart(", validationError),
          "reject malformed project Lua source before attaching it");
    check(!validationError.empty(), "provide Lua syntax error details to the editor");
    check(system.start(scene, (root / "Assets").string()), "start script system");
    check(system.isRunning(), "system reports running");
    check(system.activeScriptCount() == 2, "two independent script instances created");
    system.update(scene, 0.25f);
    system.update(scene, 0.5f);
    const auto* moved = scene.transform(entity);
    check(moved && moved->value.position.x > 1.7f && moved->value.position.y == 2.0f,
          "Lua can move its bound scene entity");
    check(moved && moved->value.rotationEuler.y == 0.5f,
          "Lua can set entity rotation");
    check(moved && moved->value.scale.x == 2.0f,
          "Lua can set entity scale");
    const auto* secondMoved = scene.transform(secondEntity);
    check(secondMoved && secondMoved->value.position.x == 10.0f &&
          secondMoved->value.position.y > 20.7f && secondMoved->value.position.z == 30.0f,
          "each Lua state controls only its own bound entity");
    check(system.interact(scene, entity, interactor),
          "dispatch interaction to the target entity Lua callback");
    moved = scene.transform(entity);
    check(moved && moved->value.position.x == static_cast<float>(interactor) &&
          moved->value.position.y == 2.0f && moved->value.position.z == 3.0f,
          "OnInteract receives the interactor EntityId in the target entity context");
    check(scene.inventory(interactor) && scene.inventory(interactor)->stacks.size() == 1 &&
          scene.inventory(interactor)->stacks[0].itemId == "wood" &&
          scene.inventory(interactor)->stacks[0].quantity == 2,
          "interactable Lua callback transfers collected items into the interacting player inventory");
    check(!system.interact(scene, entity, aige::InvalidEntity),
          "reject interaction attempts without a valid interactor");
    check(!system.interact(scene, secondEntity, interactor),
          "reject interaction with an entity lacking InteractableComponent");
    scene.transform(entity)->value.position = {1.0f, 0.0f, 0.0f};
    aige::EntityId nearestInteractionTarget = aige::InvalidEntity;
    std::string nearestInteractionPrompt;
    check(system.interactNearest(scene, interactor, &nearestInteractionTarget,
                                 &nearestInteractionPrompt),
          "interact with the nearest enabled scripted interactable");
    check(nearestInteractionTarget == entity && nearestInteractionPrompt == "Interact",
          "nearest interaction returns the target entity and its prompt");
    system.stop();
    check(!system.isRunning(), "system stops");
    check(system.activeScriptCount() == 0, "stop clears script instances");

    // Play startup is atomic: one broken enabled script must not leave a partial game running.
    aige::Scene partialFailureScene;
    const auto validBeforeFailure = partialFailureScene.createEntity("Valid Before Failure");
    const auto missingScriptEntity = partialFailureScene.createEntity("Missing Script");
    writeFile(root / "Assets" / "valid_before_failure.lua",
        "function OnStart() end\nfunction OnUpdate(dt) end\n");
    check(partialFailureScene.setScript(validBeforeFailure,
        aige::ScriptComponent{"valid_before_failure.lua", true}),
        "attach valid script before missing-script startup failure");
    check(partialFailureScene.setScript(missingScriptEntity,
        aige::ScriptComponent{"missing.lua", true}),
        "attach enabled script whose file is missing");
    aige::ScriptSystem partialFailureSystem;
    check(!partialFailureSystem.start(partialFailureScene, (root / "Assets").string()),
        "reject startup when any enabled Lua script file is missing");
    check(!partialFailureSystem.isRunning() && partialFailureSystem.activeScriptCount() == 0,
        "failed startup clears every previously created Lua instance");
    check(!partialFailureSystem.lastError().empty(),
        "missing-script startup failure exposes a useful diagnostic");

    aige::Scene onStartFailureScene;
    const auto onStartFailureEntity = onStartFailureScene.createEntity("OnStart Failure");
    writeFile(root / "Assets" / "on_start_failure.lua",
        "function OnStart() error('intentional startup failure') end\n");
    check(onStartFailureScene.setScript(onStartFailureEntity,
        aige::ScriptComponent{"on_start_failure.lua", true}),
        "attach script with a failing OnStart callback");
    aige::ScriptSystem onStartFailureSystem;
    check(!onStartFailureSystem.start(onStartFailureScene, (root / "Assets").string()),
        "reject startup when an enabled script OnStart callback fails");
    check(!onStartFailureSystem.isRunning() && onStartFailureSystem.activeScriptCount() == 0,
        "OnStart failure leaves no partially running script system");
    check(onStartFailureSystem.lastError().find("OnStart failed") != std::string::npos,
        "OnStart failure reports which lifecycle callback failed");

    // A fresh run must reload script state and invoke OnStart exactly once.
    check(system.start(scene, (root / "Assets").string()), "restart script system");
    system.update(scene, 0.1f);
    system.stop();

    const auto disabled = scene.createEntity("Disabled Script");
    writeFile(root / "Assets" / "disabled.lua", "function OnStart() error('must not run') end");
    check(scene.setScript(disabled, aige::ScriptComponent{"disabled.lua", false}),
          "attach disabled script");
    check(system.start(scene, (root / "Assets").string()), "start with disabled script");
    check(system.activeScriptCount() == 2, "disabled script is skipped while enabled scripts start");
    system.stop();

    const auto invalid = scene.createEntity("Traversal Script");
    check(!scene.setScript(invalid, aige::ScriptComponent{"../outside.lua", true}),
          "scene rejects traversal script path");


    // End-to-end gameplay smoke test: the real reusable controller, input,
    // ScriptSystem, and collision-aware physics all run together without a window.
    const auto gameplayRoot = root / "gameplay";
    const auto gameplayAssets = gameplayRoot / "Assets";
    std::filesystem::create_directories(gameplayAssets, error);
    const auto controllerSource = std::filesystem::path(AIGE_SOURCE_DIR) /
        "engine" / "scripts" / "character_controller.lua";
    std::filesystem::copy_file(controllerSource, gameplayAssets / "character_controller.lua",
        std::filesystem::copy_options::overwrite_existing, error);
    check(!error, "copy the production character controller into the gameplay test project");

    aige::Scene gameplayScene;
    const auto gameplayFloor = gameplayScene.createEntity("Floor");
    const auto gameplayWall = gameplayScene.createEntity("Wall");
    const auto gameplayPlayer = gameplayScene.createEntity("Player");
    gameplayScene.transform(gameplayFloor)->value.position = {0.0f, -0.5f, 0.0f};
    gameplayScene.transform(gameplayWall)->value.position = {0.0f, 0.0f, -2.0f};
    gameplayScene.transform(gameplayPlayer)->value.position = {0.0f, 0.5f, 0.0f};
    aige::RigidBody gameplayFloorBody;
    gameplayFloorBody.isStatic = true;
    gameplayFloorBody.useGravity = false;
    aige::RigidBody gameplayWallBody;
    gameplayWallBody.isStatic = true;
    gameplayWallBody.useGravity = false;
    aige::RigidBody gameplayPlayerBody;
    aige::PhysicsWorld gameplayPhysics;
    check(gameplayPhysics.addBoxBody(gameplayFloor, {{5.0f, 0.5f, 5.0f}}, gameplayFloorBody) &&
          gameplayPhysics.addBoxBody(gameplayWall, {{2.0f, 2.0f, 0.5f}}, gameplayWallBody) &&
          gameplayPhysics.addBoxBody(gameplayPlayer, {{0.5f, 0.5f, 0.5f}}, gameplayPlayerBody),
          "create floor, wall, and gravity-enabled player physics bodies");
    aige::PhysicsComponent floorComponent;
    floorComponent.body.isStatic = true;
    floorComponent.body.useGravity = false;
    aige::PhysicsComponent wallComponent;
    wallComponent.body.isStatic = true;
    wallComponent.body.useGravity = false;
    aige::PhysicsComponent playerComponent;
    check(gameplayScene.setPhysics(gameplayFloor, floorComponent) &&
          gameplayScene.setPhysics(gameplayWall, wallComponent) &&
          gameplayScene.setPhysics(gameplayPlayer, playerComponent) &&
          gameplayScene.setScript(gameplayPlayer, aige::ScriptComponent{"character_controller.lua", true}),
          "attach floor, wall, player physics, and the production Lua controller");

    aige::ScriptSystem gameplayScripts;
    check(gameplayScripts.start(gameplayScene, gameplayAssets.string(), &gameplayPhysics),
          "start the real player controller through ScriptSystem with physics bound");
    gameplayScripts.setKeyDown("W", true);
    gameplayScripts.update(gameplayScene, 0.1f);
    const auto* gameplayTransform = gameplayScene.transform(gameplayPlayer);
    check(gameplayTransform && std::abs(gameplayTransform->value.position.z + 0.5f) < 0.002f,
          "integrated controller moves forward on W along negative Z");
    gameplayScripts.update(gameplayScene, 0.1f);
    gameplayScripts.update(gameplayScene, 0.1f);
    check(gameplayTransform && std::abs(gameplayTransform->value.position.z + 1.0f) < 0.003f,
          "integrated controller stops at a solid wall instead of passing through it");
    gameplayScripts.setKeyDown("W", false);
    gameplayScripts.update(gameplayScene, 0.016f);
    gameplayScripts.setKeyDown("S", true);
    gameplayScripts.update(gameplayScene, 0.1f);
    gameplayScripts.update(gameplayScene, 0.1f);
    check(gameplayTransform && std::abs(gameplayTransform->value.position.z) < 0.003f,
          "integrated controller moves backward on S and returns to its start");
    gameplayScripts.setKeyDown("S", false);
    gameplayScripts.update(gameplayScene, 0.016f);
    gameplayScripts.setKeyDown("Space", true);
    gameplayScripts.update(gameplayScene, 0.016f);
    const auto* integratedBody = gameplayPhysics.rigidBody(gameplayPlayer);
    check(integratedBody && std::abs(integratedBody->velocity.y - 7.0f) < 0.001f,
          "integrated controller triggers a physics-backed jump with Space");
    gameplayPhysics.step(gameplayScene, 1.0f / 60.0f);
    const float airborneHeight = gameplayScene.transform(gameplayPlayer)->value.position.y;
    const float airborneVelocity = integratedBody ? integratedBody->velocity.y : 0.0f;
    gameplayScripts.setKeyDown("Space", false);
    gameplayScripts.update(gameplayScene, 0.016f);
    gameplayScripts.setKeyDown("Space", true);
    gameplayScripts.update(gameplayScene, 0.016f);
    check(airborneHeight > 0.5f && integratedBody &&
          integratedBody->velocity.y <= airborneVelocity + 0.001f &&
          integratedBody->velocity.y > 0.0f,
          "integrated controller cannot trigger a second jump while airborne");
    gameplayScripts.setKeyDown("Space", false);
    gameplayScripts.update(gameplayScene, 0.016f);
    for (int frame = 0; frame < 180; ++frame) {
        gameplayPhysics.step(gameplayScene, 1.0f / 60.0f);
    }
    check(gameplayScene.transform(gameplayPlayer)->value.position.y > 0.49f &&
          gameplayScene.transform(gameplayPlayer)->value.position.y < 0.52f &&
          gameplayPhysics.isGrounded(gameplayScene, gameplayPlayer),
          "gravity brings the player back to the floor without falling through it");
    gameplayScripts.stop();
    std::filesystem::remove_all(gameplayRoot, error);

    const auto resourceRoot = root / "resource";
    const auto resourceAssets = resourceRoot / "Assets";
    std::filesystem::create_directories(resourceAssets, error);
    const auto pickupSource = std::filesystem::path(AIGE_SOURCE_DIR) /
        "engine" / "scripts" / "resource_pickup.lua";
    std::filesystem::copy_file(pickupSource, resourceAssets / "resource_pickup.lua",
        std::filesystem::copy_options::overwrite_existing, error);
    check(!error, "copy the production resource pickup script into the test project");

    aige::Scene resourceScene;
    const auto resourcePlayer = resourceScene.createEntity("Player");
    const auto woodNode = resourceScene.createEntity("Oak Tree");
    check(resourceScene.setInteractable(woodNode,
        aige::InteractableComponent{true, "Gather wood", 3.0f}) &&
        resourceScene.setScript(woodNode,
            aige::ScriptComponent{"resource_pickup.lua", true}),
        "configure a one-time harvestable resource node");
    aige::ScriptSystem resourceScripts;
    check(resourceScripts.start(resourceScene, resourceAssets.string()),
        "start the production resource pickup script");
    aige::EntityId harvestedTarget = aige::InvalidEntity;
    std::string harvestPrompt;
    check(resourceScripts.interactNearest(resourceScene, resourcePlayer,
        &harvestedTarget, &harvestPrompt),
        "player can harvest the nearest resource node");
    check(harvestedTarget == woodNode && harvestPrompt == "Gather wood",
        "harvest dispatch identifies the resource and its prompt");
    check(resourceScene.inventory(resourcePlayer) &&
        resourceScene.inventory(resourcePlayer)->stacks.size() == 1 &&
        resourceScene.inventory(resourcePlayer)->stacks[0].itemId == "wood" &&
        resourceScene.inventory(resourcePlayer)->stacks[0].quantity == 1,
        "harvesting transfers one wood into the player's inventory");
    check(resourceScene.interactable(woodNode) &&
        !resourceScene.interactable(woodNode)->enabled,
        "successful harvest disables the resource interaction component");
    check(!resourceScripts.interactNearest(resourceScene, resourcePlayer),
        "a harvested resource cannot be collected a second time");
    resourceScripts.stop();
    std::filesystem::remove_all(resourceRoot, error);


    // Combined survival loop: resource gathering -> crafting -> player/enemy combat.
    // All gameplay actors run together under the production ScriptSystem.
    const auto survivalRoot = root / "combined_survival";
    const auto survivalAssets = survivalRoot / "Assets";
    std::filesystem::create_directories(survivalAssets, error);
    auto readProductionScript = [](const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(input),
                           std::istreambuf_iterator<char>()};
    };
    const auto productionScripts = std::filesystem::path(AIGE_SOURCE_DIR) / "engine" / "scripts";
    const std::string meleeSource = readProductionScript(productionScripts / "melee_combat.lua");
    const std::string combinedControllerScript = readProductionScript(productionScripts / "character_controller.lua");
    const std::string craftingSource = readProductionScript(productionScripts / "crafting.lua");
    const std::string pickupScriptContents = readProductionScript(productionScripts / "resource_pickup.lua");
    const std::string enemySource = readProductionScript(productionScripts / "enemy_chase.lua");
    check(!meleeSource.empty() && !combinedControllerScript.empty() && !craftingSource.empty() &&
          !pickupScriptContents.empty() && !enemySource.empty(),
          "load all production scripts required by the combined survival loop");
    auto renameLuaCallback = [](std::string source, const std::string& oldName,
                                const std::string& newName) {
        const std::string needle = "function " + oldName;
        const std::string renamed = "function " + newName;
        std::size_t position = 0;
        while ((position = source.find(needle, position)) != std::string::npos) {
            source.replace(position, needle.size(), renamed);
            position += renamed.size();
        }
        return source;
    };
    const std::string namedMelee = renameLuaCallback(
        renameLuaCallback(meleeSource, "OnStart()", "MeleeCombat_OnStart()"),
        "OnUpdate(dt)", "MeleeCombat_OnUpdate(dt)");
    const std::string namedController = renameLuaCallback(
        renameLuaCallback(combinedControllerScript, "OnStart()", "CharacterController_OnStart()"),
        "OnUpdate(dt)", "CharacterController_OnUpdate(dt)");
    const std::string playerCallbacks =
        "\\nfunction OnStart()\\n    MeleeCombat_OnStart()\\n    CharacterController_OnStart()\\nend"
        "\\nfunction OnUpdate(dt)\\n    CharacterController_OnUpdate(dt)\\n    MeleeCombat_OnUpdate(dt)\\nend\\n";
    check(writeFile(survivalAssets / "player_survival.lua",
                    namedMelee + "\\n\\n" + namedController + "\\n\\n" +
                    craftingSource + playerCallbacks) &&
          writeFile(survivalAssets / "resource_pickup.lua", pickupScriptContents) &&
          writeFile(survivalAssets / "enemy_chase.lua", enemySource),
          "assemble the player gameplay script and copy production resource/enemy scripts");

    aige::Scene survivalScene;
    const auto survivalPlayer = survivalScene.createEntity("Player");
    const auto survivalEnemy = survivalScene.createEntity("ForestEnemy");
    survivalScene.transform(survivalEnemy)->value.position = {0.0f, 0.0f, 1.0f};
    check(survivalScene.setMesh(survivalPlayer, "Assets/player.obj") &&
          survivalScene.setMesh(survivalEnemy, "Assets/enemy.obj") &&
          survivalScene.setHealth(survivalPlayer, {100.0f, 100.0f}) &&
          survivalScene.setHealth(survivalEnemy, {60.0f, 60.0f}) &&
          survivalScene.setScript(survivalPlayer,
              aige::ScriptComponent{"player_survival.lua", true}) &&
          survivalScene.setScript(survivalEnemy,
              aige::ScriptComponent{"enemy_chase.lua", true}),
          "create health-bearing player and enemy with their production gameplay scripts");

    std::vector<aige::EntityId> gatheredNodes;
    for (int i = 0; i < 5; ++i) {
        const auto node = survivalScene.createEntity(i < 3 ? "Oak Resource" : "Stone Resource");
        survivalScene.transform(node)->value.position = {
            static_cast<float>(i) * 0.1f, 0.0f, 0.25f};
        check(survivalScene.setInteractable(node,
                  aige::InteractableComponent{true, "Gather", 3.0f}) &&
              survivalScene.setScript(node,
                  aige::ScriptComponent{"resource_pickup.lua", true}),
              "configure a harvestable resource with the production pickup script");
        gatheredNodes.push_back(node);
    }

    aige::PhysicsWorld survivalPhysics;
    aige::RigidBody playerBody;
    playerBody.useGravity = false;
    aige::RigidBody enemyBody;
    enemyBody.useGravity = false;
    check(survivalPhysics.addBoxBody(survivalPlayer, {{0.5f, 0.5f, 0.5f}}, playerBody) &&
          survivalPhysics.addBoxBody(survivalEnemy, {{0.5f, 0.5f, 0.5f}}, enemyBody),
          "create player and enemy physics bodies for their gameplay controllers");
    aige::ScriptSystem survivalScripts;
    check(survivalScripts.start(survivalScene, survivalAssets.string(), &survivalPhysics),
          "start player, enemy and resource scripts together in one gameplay session");

    int gatheredCount = 0;
    for (int i = 0; i < 5; ++i) {
        aige::EntityId gathered = aige::InvalidEntity;
        check(survivalScripts.interactNearest(survivalScene, survivalPlayer, &gathered),
              "player gathers a resource while the combined gameplay session is running");
        if (gathered != aige::InvalidEntity) ++gatheredCount;
    }
    const auto* gatheredInventory = survivalScene.inventory(survivalPlayer);
    const auto woodStack = gatheredInventory ? std::find_if(
        gatheredInventory->stacks.begin(), gatheredInventory->stacks.end(),
        [](const aige::InventoryStack& stack) { return stack.itemId == "wood"; })
        : std::vector<aige::InventoryStack>::const_iterator{};
    const auto stoneStack = gatheredInventory ? std::find_if(
        gatheredInventory->stacks.begin(), gatheredInventory->stacks.end(),
        [](const aige::InventoryStack& stack) { return stack.itemId == "stone"; })
        : std::vector<aige::InventoryStack>::const_iterator{};
    check(gatheredCount == 5 && gatheredInventory &&
          gatheredInventory->stacks.size() == 2 &&
          woodStack != gatheredInventory->stacks.end() && woodStack->quantity == 3 &&
          stoneStack != gatheredInventory->stacks.end() && stoneStack->quantity == 2,
          "five harvest interactions transfer three wood and two stone into player inventory");
    check(gatheredInventory && gatheredInventory->stacks.size() == 2,
          "gathering produces distinct wood and stone ingredient stacks");

    aige::LuaRuntime survivalCrafter;
    check(survivalCrafter.initialize() &&
          survivalCrafter.bindEntity(survivalScene, survivalPlayer) &&
          survivalCrafter.executeFile((survivalAssets / "player_survival.lua").string()),
          "load the crafting API against the live player inventory");
    check(survivalCrafter.executeString(
        "assert(crafting.craft({ingredients={{item_id='wood', quantity=3},"
        "{item_id='stone', quantity=2}},result={item_id='wooden_axe', quantity=1}}));"
        "assert(entity.get_item_count('wood') == 0);"
        "assert(entity.get_item_count('stone') == 0);"
        "assert(entity.get_item_count('wooden_axe') == 1)"),
        "craft a wooden axe from resources gathered during the same survival session");

    survivalScripts.setMouseButtonDown("Left", true);
    survivalScripts.update(survivalScene, 1.0f / 60.0f);
    check(survivalScene.health(survivalEnemy) &&
          std::abs(survivalScene.health(survivalEnemy)->current - 35.0f) < 0.001f,
          "player melee input damages the live enemy during the combined session");
    check(survivalScene.health(survivalPlayer) &&
          survivalScene.health(survivalPlayer)->current < 100.0f,
          "enemy AI attacks the player while the player is fighting");

    survivalScripts.setMouseButtonDown("Left", false);
    survivalScripts.update(survivalScene, 1.0f / 60.0f);
    survivalScripts.setMouseButtonDown("Left", true);
    survivalScripts.update(survivalScene, 1.0f / 60.0f);
    survivalScripts.setMouseButtonDown("Left", false);
    survivalScripts.update(survivalScene, 1.0f / 60.0f);
    survivalScripts.setMouseButtonDown("Left", true);
    survivalScripts.update(survivalScene, 1.0f / 60.0f);
    check(survivalScene.health(survivalEnemy) &&
          std::abs(survivalScene.health(survivalEnemy)->current) < 0.001f,
          "repeated attack presses defeat the enemy without negative health");
    const float playerHealthAfterVictory = survivalScene.health(survivalPlayer)
        ? survivalScene.health(survivalPlayer)->current : 0.0f;
    for (int i = 0; i < 120; ++i)
        survivalScripts.update(survivalScene, 1.0f / 60.0f);
    check(survivalScene.health(survivalPlayer) &&
          std::abs(survivalScene.health(survivalPlayer)->current -
                   playerHealthAfterVictory) < 0.001f,
          "defeated enemy stops its AI and cannot keep damaging the player");
    check(survivalScene.inventory(survivalPlayer) &&
          survivalScene.inventory(survivalPlayer)->stacks.size() == 1 &&
          survivalScene.inventory(survivalPlayer)->stacks[0].itemId == "wooden_axe",
          "crafted equipment remains in the player's inventory after combat");

    survivalScene.health(survivalEnemy)->current = 60.0f;
    survivalScene.health(survivalPlayer)->current = 0.0f;
    const auto positionBeforeDefeat = survivalScene.transform(survivalPlayer)->value.position;
    survivalScripts.setKeyDown("W", true);
    survivalScripts.setMouseButtonDown("Left", true);
    survivalScripts.update(survivalScene, 0.1f);
    const auto positionAfterDefeat = survivalScene.transform(survivalPlayer)->value.position;
    check(std::abs(positionAfterDefeat.x - positionBeforeDefeat.x) < 0.001f &&
          std::abs(positionAfterDefeat.z - positionBeforeDefeat.z) < 0.001f,
          "defeated player controller blocks movement input");
    check(survivalScene.health(survivalEnemy) &&
          std::abs(survivalScene.health(survivalEnemy)->current - 60.0f) < 0.001f,
          "defeated player combat script cannot damage enemies");
    check(survivalScene.health(survivalPlayer) &&
          std::abs(survivalScene.health(survivalPlayer)->current) < 0.001f,
          "enemy AI does not attack a defeated player");

    const auto progressPath = survivalRoot / "survival_progress.aige";
    aige::Scene reloadedProgress;
    check(survivalScene.saveToFile(progressPath.string()) &&
          reloadedProgress.loadFromFile(progressPath.string()),
          "save and reload the survival session after combat and player defeat");
    const auto* persistedInventory = reloadedProgress.inventory(survivalPlayer);
    check(persistedInventory && persistedInventory->stacks.size() == 1 &&
          persistedInventory->stacks[0].itemId == "wooden_axe" &&
          persistedInventory->stacks[0].quantity == 1,
          "saved survival progress preserves crafted equipment");
    check(reloadedProgress.health(survivalPlayer) &&
          std::abs(reloadedProgress.health(survivalPlayer)->current) < 0.001f &&
          reloadedProgress.health(survivalPlayer)->maximum == 100.0f,
          "saved survival progress preserves the player's defeated health state");
    check(reloadedProgress.health(survivalEnemy) &&
          std::abs(reloadedProgress.health(survivalEnemy)->current - 60.0f) < 0.001f,
          "saved survival progress preserves enemy health");
    check(reloadedProgress.interactable(gatheredNodes.front()) &&
          !reloadedProgress.interactable(gatheredNodes.front())->enabled,
          "saved survival progress preserves already harvested resource nodes");
    survivalScripts.stop();
    std::filesystem::remove_all(survivalRoot, error);

    validateProjectLuaScripts();
    std::filesystem::remove_all(root, error);
    if (failures != 0) {
        std::cerr << failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All ScriptSystem tests passed.\n";
    return 0;
}
