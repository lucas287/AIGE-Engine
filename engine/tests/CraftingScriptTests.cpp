#include "aige/scripting/LuaRuntime.hpp"
#include "aige/scene/Scene.hpp"

#include <filesystem>
#include <iostream>

int main() {
    aige::Scene scene;
    const auto player = scene.createEntity("Crafter");
    aige::LuaRuntime runtime;
    if (!runtime.initialize() || !runtime.bindEntity(scene, player)) {
        std::cerr << "[FAIL] initialize crafting runtime\n";
        return 1;
    }

    const auto script = std::filesystem::path(AIGE_SOURCE_DIR) /
        "engine/scripts/crafting.lua";
    if (!runtime.executeFile(script.string())) {
        std::cerr << "[FAIL] load crafting.lua: " << runtime.lastError() << '\n';
        return 1;
    }
    if (!runtime.executeString(
        "assert(entity.add_item('wood', 5)); "
        "assert(entity.add_item('stone', 3)); "
        "axe = { ingredients = {"
        "{item_id='wood', quantity=3}, {item_id='stone', quantity=2}}, "
        "result = {item_id='wooden_axe', quantity=1} }; "
        "assert(crafting.craft(axe)); "
        "assert(entity.get_item_count('wood') == 2); "
        "assert(entity.get_item_count('stone') == 1); "
        "assert(entity.get_item_count('wooden_axe') == 1)")) {
        std::cerr << "[FAIL] successful recipe craft: " << runtime.lastError() << '\n';
        return 1;
    }
    if (!runtime.executeString(
        "assert(not crafting.craft({ingredients={{item_id='wood', quantity=99}}, "
        "result={item_id='bad_output', quantity=1}})); "
        "assert(entity.get_item_count('wood') == 2); "
        "assert(entity.get_item_count('bad_output') == 0); "
        "assert(not crafting.craft({ingredients={}, "
        "result={item_id='invalid', quantity=1}})); "
        "assert(not crafting.craft({ingredients={{item_id='wood', quantity=1}}, "
        "result={item_id='invalid', quantity=0}}))")) {
        std::cerr << "[FAIL] invalid or unaffordable recipe: " << runtime.lastError() << '\n';
        return 1;
    }
    std::cout << "All crafting script tests passed.\n";
    return 0;
}
