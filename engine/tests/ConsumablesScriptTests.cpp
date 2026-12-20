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
        "assert(entity.add_item('small_potion', 2)); "
        "local ok, healed = consumables.use('small_potion'); "
        "assert(ok and healed == 35); "
        "assert(entity.get_health() == 75); "
        "assert(entity.get_item_count('small_potion') == 1); "
        "local ok2, healed2 = consumables.use('cooked_meat', 2); "
        "assert(ok2 and healed2 == 25); "
        "assert(entity.get_health() == 100); "
        "assert(entity.get_item_count('cooked_meat') == 0)";
    if (!runtime.executeString(success)) {
        std::cerr << "[FAIL] successful consumable use: " << runtime.lastError() << '\n';
        return 1;
    }

    const char* rejected =
        "assert(entity.add_item('berries', 1)); "
        "local full, reason = consumables.use('berries'); "
        "assert(not full and reason == 'health_full_or_unavailable'); "
        "assert(entity.get_item_count('berries') == 1); "
        "local missing = consumables.use('small_potion'); "
        "assert(not missing and entity.get_item_count('small_potion') == 1); "
        "local unknown = consumables.use('mystery_food'); "
        "assert(not unknown and entity.get_item_count('mystery_food') == 0); "
        "local bad = consumables.use('berries', 0); "
        "assert(not bad and entity.get_item_count('berries') == 1)";
    if (!runtime.executeString(rejected)) {
        std::cerr << "[FAIL] rejected consumable use: " << runtime.lastError() << '\n';
        return 1;
    }

    std::cout << "All consumables script tests passed.\n";
    return 0;
}
