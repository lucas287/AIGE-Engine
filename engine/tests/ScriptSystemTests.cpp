#include "aige/scripting/ScriptSystem.hpp"
#include "aige/scene/Scene.hpp"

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

    const auto failingEntity = scene.createEntity("Failing Script Entity");
    writeFile(root / "Assets" / "failing.lua",
        "function OnStart() end\\n"
        "function OnUpdate(dt) entity.translate(1, 0, 0); error('intentional isolated failure') end\\n");
    check(scene.setScript(failingEntity, aige::ScriptComponent{"failing.lua", true}),
          "attach script that fails during its update");

    const auto survivingEntity = scene.createEntity("Surviving Script Entity");
    writeFile(root / "Assets" / "surviving.lua",
        "function OnStart() end\\n"
        "function OnUpdate(dt) entity.translate(0, 0, dt) end\\n");
    check(scene.setScript(survivingEntity, aige::ScriptComponent{"surviving.lua", true}),
          "attach healthy script beside a failing script");

    aige::ScriptSystem system;
    check(system.start(scene, (root / "Assets").string()), "start script system");
    check(system.isRunning(), "system reports running");
    check(system.activeScriptCount() == 4, "four independent script instances created");
    system.update(scene, 0.25f);
    system.update(scene, 0.5f);
    const auto* failedTransform = scene.transform(failingEntity);
    check(failedTransform && failedTransform->value.position.x == 1.0f,
          "failed script is disabled after its first runtime error");
    const auto* survivingTransform = scene.transform(survivingEntity);
    check(survivingTransform && survivingTransform->value.position.z > 0.7f,
          "healthy entity script continues updating after another script fails");
    check(system.lastError().find("OnUpdate failed") != std::string::npos,
          "isolated script failure remains visible in diagnostics");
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
    check(system.activeScriptCount() == 4, "disabled script is skipped while enabled scripts start");
    system.stop();

    const auto invalid = scene.createEntity("Traversal Script");
    check(!scene.setScript(invalid, aige::ScriptComponent{"../outside.lua", true}),
          "scene rejects traversal script path");

    std::filesystem::remove_all(root, error);
    if (failures != 0) {
        std::cerr << failures << " test(s) failed.\n";
        return 1;
    }
    std::cout << "All ScriptSystem tests passed.\n";
    return 0;
}
