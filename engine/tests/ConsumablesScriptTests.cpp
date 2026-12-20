#include "aige/scripting/LuaRuntime.hpp"
#include "aige/scene/Scene.hpp"

#include <filesystem>
#include <iostream>

int main() {
    aige::Scene scene;
    const auto player = scene.createEntity("Survivor");
    if (!scene.setHealth(player, {40.0f, 100.0f})) {
        std::cerr << "[FAIL] set initial health\n";
        return 1;
    }

    aige::LuaRuntime runtime;
    if (!runtime.initialize() || !runtime.bindEntity(scene, player)) {
        std::cerr << "[FAIL] initialize consumables runtime\n";
        return 1;
    }
    const auto script = std::filesystem::path(AIGE_SOURCE_DIR) /
        "engine/scripts/consumables.lua";
    if (!runtime.executeFile(script.string())) {
        std::cerr << "[FAIL] load consumables.lua: " << runtime.lastError() << '\n';
        return 1;
    }

    const char* success =
        "assert(entity.get_health() == 40, 'initial health'); "
        "assert(entity.get_max_health() == 100, 'maximum health'); "
        "assert(entity.add_item('small_potion', 2), 'add potion'); "
        "local ok, healed = consumables.use('small_potion'); "
        "assert(ok, 'potion should be used'); "
        "assert(healed == 35, 'potion healing amount'); "
        "assert(entity.get_health() == 75, 'health after potion'); "
        "assert(entity.get_item_count('small_potion') == 1, 'potion consumed'); "
        "assert(entity.add_item('cooked_meat', 2), 'add cooked meat'); "
        "local ok2, healed2 = consumables.use('cooked_meat', 2); "
        "assert(ok2, 'meat should be used'); "
        "assert(healed2 == 25, 'healing should clamp to missing health'); "
        "assert(entity.get_health() == 100, 'health should clamp to maximum'); "
        "assert(entity.get_item_count('cooked_meat') == 0, 'meat consumed')";
    if (!runtime.executeString(success)) {
        std::cerr << "[FAIL] successful consumable use: " << runtime.lastError() << '\n';
        return 1;
    }

    const char* rejected =
        "assert(entity.add_item('berries', 1), 'add berries'); "
        "local full, reason = consumables.use('berries'); "
        "assert(not full and reason == 'health_full_or_unavailable', 'full health rejection'); "
        "assert(entity.get_item_count('berries') == 1, 'berries retained at full health'); "
        "local missing = consumables.use('small_potion'); "
        "assert(not missing and entity.get_item_count('small_potion') == 1, 'missing potion retained'); "
        "local unknown = consumables.use('mystery_food'); "
        "assert(not unknown and entity.get_item_count('mystery_food') == 0, 'unknown item rejected'); "
        "local bad = consumables.use('berries', 0); "
        "assert(not bad and entity.get_item_count('berries') == 1, 'invalid quantity rejected')";
    if (!runtime.executeString(rejected)) {
        std::cerr << "[FAIL] rejected consumable use: " << runtime.lastError() << '\n';
        return 1;
    }

    std::cout << "All consumables script tests passed.\n";
    return 0;
}
