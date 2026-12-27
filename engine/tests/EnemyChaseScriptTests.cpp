#include "aige/physics/PhysicsWorld.hpp"
#include "aige/scripting/LuaRuntime.hpp"
#include "aige/scene/Scene.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>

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
    aige::Scene scene;
    const aige::EntityId enemy = scene.createEntity("Enemy");
    const aige::EntityId player = scene.createEntity("Player");
    check(scene.setHealth(enemy, {60.0f, 60.0f}),
          "give the enemy health so its controller recognizes it as alive");
    check(scene.setMesh(player, "Assets/player.obj"),
          "mark the player as a detectable mesh");
    check(scene.setHealth(player, {100.0f, 100.0f}),
          "give the player health for enemy attacks");
    scene.transform(player)->value.position = {0.0f, 0.0f, 1.0f};
    const aige::EntityId scenery = scene.createEntity("Rock");
    check(scene.setMesh(scenery, "Assets/rock.obj"),
          "create nearby scenery without health");
    scene.transform(scenery)->value.position = {0.0f, 0.0f, 0.5f};

    aige::PhysicsWorld physics;
    check(physics.addBoxBody(enemy),
          "create a physics body for the enemy controller");

    aige::LuaRuntime runtime;
    check(runtime.initialize() && runtime.bindEntity(scene, enemy),
          "initialize enemy AI on the enemy entity");
    runtime.bindPhysicsWorld(physics);

    const auto scriptPath = std::filesystem::path(AIGE_SOURCE_DIR) /
        "engine/scripts/enemy_chase.lua";
    check(runtime.executeFile(scriptPath.string()),
          "load the repository enemy AI controller");
    check(runtime.callFunction("OnStart"),
          "initialize enemy AI state");

    check(runtime.callFunction("OnUpdate", 1.0f / 60.0f),
          "run enemy attack update");
    const aige::HealthComponent* health = scene.health(player);
    check(health && std::abs(health->current - 90.0f) < 0.001f,
          "enemy attacks the player inside melee range");

    check(runtime.callFunction("OnUpdate", 0.5f),
          "run enemy update during attack cooldown");
    health = scene.health(player);
    check(health && std::abs(health->current - 90.0f) < 0.001f,
          "enemy respects its attack cooldown");

    scene.transform(player)->value.position = {0.0f, 0.0f, 5.0f};
    for (int frame = 0; frame < 5; ++frame) {
        check(runtime.callFunction("OnUpdate", 0.1f),
              "run enemy pursuit update");
    }
    const float enemyZ = scene.transform(enemy)->value.position.z;
    check(enemyZ > 0.0f && enemyZ < 5.0f,
          "enemy pursues the living player and ignores nearby scenery");

    scene.transform(player)->value.position = {0.0f, 0.0f, 20.0f};
    check(runtime.callFunction("OnUpdate", 0.1f),
          "run enemy update after the player leaves detection range");
    const float returningZ = scene.transform(enemy)->value.position.z;
    check(returningZ < enemyZ,
          "enemy returns toward its starting position after losing the target");

    scene.health(player)->current = 0.0f;
    scene.transform(player)->value.position = {0.0f, 0.0f, 1.0f};
    check(runtime.callFunction("OnUpdate", 0.1f),
          "run enemy update when the nearby player is defeated");
    check(std::abs(scene.health(player)->current) < 0.001f,
          "enemy does not attack entities with zero health");

    return failures == 0 ? 0 : 1;
}
