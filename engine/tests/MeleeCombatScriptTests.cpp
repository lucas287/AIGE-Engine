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
    const aige::EntityId player = scene.createEntity("Player");
    const aige::EntityId enemy = scene.createEntity("Training Dummy");
    scene.transform(enemy)->value.position = {0.0f, 0.0f, 2.0f};
    check(scene.setMesh(enemy, "Assets/training_dummy.obj"),
          "mark the training dummy as a targetable mesh");
    check(scene.setHealth(enemy, {40.0f, 40.0f}),
          "give the training dummy persistent health");

    aige::LuaRuntime runtime;
    check(runtime.initialize() && runtime.bindEntity(scene, player),
          "initialize melee controller on the player");
    const auto scriptPath = std::filesystem::path(AIGE_SOURCE_DIR) /
        "engine/scripts/melee_combat.lua";
    check(runtime.executeFile(scriptPath.string()),
          "load the repository melee combat controller");
    check(runtime.callFunction("OnStart"),
          "bind left mouse as the attack action");

    runtime.setMouseButtonDown("Left", true);
    check(runtime.callFunction("OnUpdate", 1.0f / 60.0f),
          "run melee attack update");
    runtime.endInputFrame();
    const aige::HealthComponent* health = scene.health(enemy);
    check(health && std::abs(health->current - 15.0f) < 0.001f,
          "left mouse hit applies configured melee damage in range");

    check(runtime.callFunction("OnUpdate", 1.0f / 60.0f),
          "run another update while attack remains held");
    health = scene.health(enemy);
    check(health && std::abs(health->current - 15.0f) < 0.001f,
          "holding attack does not repeat hits without a new press");

    runtime.setMouseButtonDown("Left", false);
    runtime.endInputFrame();
    scene.transform(enemy)->value.position = {0.0f, 0.0f, 3.0f};
    runtime.setMouseButtonDown("Left", true);
    check(runtime.callFunction("OnUpdate", 1.0f / 60.0f),
          "run attack update against an out-of-range target");
    health = scene.health(enemy);
    check(health && std::abs(health->current - 15.0f) < 0.001f,
          "melee attack cannot damage targets beyond its range");

    scene.transform(enemy)->value.position = {0.0f, 0.0f, 1.5f};
    runtime.setMouseButtonDown("Left", false);
    runtime.endInputFrame();
    runtime.setMouseButtonDown("Left", true);
    check(runtime.callFunction("OnUpdate", 1.0f / 60.0f),
          "run a second valid melee attack");
    health = scene.health(enemy);
    check(health && std::abs(health->current) < 0.001f,
          "melee damage defeats the target without negative health");

    return failures == 0 ? 0 : 1;
}
