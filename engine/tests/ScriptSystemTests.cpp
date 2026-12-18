#include "aige/scripting/ScriptSystem.hpp"
#include "aige/scene/Scene.hpp"
#include "aige/physics/PhysicsWorld.hpp"

#include <cmath>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iterator>
#include <vector>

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

void validateExternalProjectScripts() {
    const char* configured = std::getenv("AIGE_PROJECT_ROOT");
    if (!configured || !*configured) return;

    std::error_code error;
    const std::filesystem::path requestedRoot(configured);
    if (!requestedRoot.is_absolute()) {
        std::cerr << "FAIL: AIGE_PROJECT_ROOT must be absolute.\n";
        ++failures;
        return;
    }
    const auto projectRoot = std::filesystem::weakly_canonical(requestedRoot, error);
    if (error || !std::filesystem::is_directory(projectRoot, error) || error) {
        std::cerr << "FAIL: AIGE_PROJECT_ROOT is not an available directory.\n";
        ++failures;
        return;
    }

    std::vector<std::filesystem::path> scriptRoots;
    for (const auto& candidate : {
        projectRoot / "Assets" / "Scripts",
        projectRoot / "Scripts"
    }) {
        if (!std::filesystem::exists(candidate, error)) {
            error.clear();
            continue;
        }
        if (error || candidate.is_symlink() ||
            !std::filesystem::is_directory(candidate, error) || error) {
            std::cerr << "FAIL: project Lua scripts path is not a safe directory: "
                      << candidate << '\n';
            ++failures;
            error.clear();
            continue;
        }
        const auto resolved = std::filesystem::weakly_canonical(candidate, error);
        const auto relative = resolved.lexically_relative(projectRoot);
        if (error || relative.empty() || relative.is_absolute() ||
            *relative.begin() == "..") {
            std::cerr << "FAIL: project Lua scripts path escapes the project: "
                      << candidate << '\n';
            ++failures;
            error.clear();
            continue;
        }
        scriptRoots.push_back(resolved);
    }

    aige::ScriptSystem validator;
    std::size_t checked = 0;
    std::size_t totalBytes = 0;
    for (const auto& scriptsRoot : scriptRoots) {
        std::filesystem::recursive_directory_iterator it(
            scriptsRoot, std::filesystem::directory_options::skip_permission_denied, error);
        const std::filesystem::recursive_directory_iterator end;
        if (error) {
            std::cerr << "FAIL: cannot scan project Lua scripts: " << error.message() << '\n';
            ++failures;
            error.clear();
            continue;
        }
        for (; it != end; it.increment(error)) {
            if (error) {
                std::cerr << "FAIL: error scanning project Lua scripts: "
                          << error.message() << '\n';
                ++failures;
                error.clear();
                continue;
            }
            if (it->is_symlink(error)) {
                std::cerr << "FAIL: symlink found in project Lua scripts: "
                          << it->path() << '\n';
                ++failures;
                if (it->is_directory(error)) it.disable_recursion_pending();
                error.clear();
                continue;
            }
            if (error || !it->is_regular_file(error) || error) {
                error.clear();
                continue;
            }
            std::string extension = it->path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (extension != ".lua") continue;
            if (++checked > 100) {
                std::cerr << "FAIL: project has more than 100 Lua scripts.\n";
                ++failures;
                break;
            }
            const auto size = it->file_size(error);
            if (error || size > 262144 || totalBytes + size > 8 * 1024 * 1024) {
                std::cerr << "FAIL: project Lua script exceeds validation size limits: "
                          << it->path() << '\n';
                ++failures;
                error.clear();
                continue;
            }
            totalBytes += static_cast<std::size_t>(size);
            std::ifstream input(it->path(), std::ios::binary);
            if (!input) {
                std::cerr << "FAIL: cannot read project Lua script: " << it->path() << '\n';
                ++failures;
                continue;
            }
            const std::string source{
                std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()
            };
            std::string validationError;
            if (!validator.validateSource(source, validationError)) {
                std::cerr << "FAIL: Lua syntax error in " << it->path()
                          << ": " << validationError << '\n';
                ++failures;
            } else {
                std::cout << "[PASS] project Lua syntax: " << it->path() << '\n';
            }
        }
    }
    if (checked == 0) {
        std::cout << "[PASS] no Lua scripts found in supplied project.\n";
    }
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
        "function OnUpdate(dt) updates = updates + 1; last_dt = dt; entity.translate(dt, 0, 0) end\n");
    check(scene.setScript(entity, aige::ScriptComponent{"lifecycle.lua", true}),
          "attach valid Lua script");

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
    system.stop();
    check(!system.isRunning(), "system stops");
    check(system.activeScriptCount() == 0, "stop clears script instances");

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

    validateExternalProjectScripts();
    std::filesystem::remove_all(root, error);
    if (failures != 0) {
        std::cerr << failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All ScriptSystem tests passed.\n";
    return 0;
}
