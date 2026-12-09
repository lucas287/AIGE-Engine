#include "aige/scene/Scene.hpp"

#include <cmath>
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

bool near(float a, float b) {
    return std::fabs(a - b) < 0.0001f;
}

} // namespace

int main() {
    namespace fs = std::filesystem;
    using aige::Scene;

    const fs::path testDir = fs::temp_directory_path() / "AIGE_SceneTests";
    std::error_code ec;
    fs::remove_all(testDir, ec);
    fs::create_directories(testDir, ec);
    check(!ec, "create temporary test directory");
    if (ec) return 1;

    Scene exhaustedScene;
    aige::SceneSnapshot exhaustedSnapshot;
    exhaustedSnapshot.nextId = std::numeric_limits<aige::EntityId>::max();
    check(exhaustedScene.restoreSnapshot(exhaustedSnapshot), "restore scene near entity ID limit");
    check(exhaustedScene.createEntity("Overflow") == aige::InvalidEntity, "prevent entity ID overflow");

    Scene scene;
    check(scene.createEntity("") == aige::InvalidEntity, "reject empty entity names");
    check(scene.createEntity("   ") == aige::InvalidEntity, "reject whitespace-only entity names");
    const auto camera = scene.createEntity("Main Camera");
    const auto player = scene.createEntity("Player");
    check(camera != aige::InvalidEntity && player > camera, "create entities with valid increasing IDs");
    check(scene.renameEntity(player, "Hero"), "rename existing entity");
    check(!scene.renameEntity(player, "   "), "reject whitespace-only entity name");
    check(scene.destroyEntity(camera), "destroy existing entity");
    check(!scene.exists(camera) && scene.exists(player), "entity existence reflects deletion");

    auto* playerTransform = scene.transform(player);
    playerTransform->value.position = {3.0f, 2.0f, -5.0f};
    playerTransform->value.rotationEuler = {0.1f, 0.2f, 0.3f};
    playerTransform->value.scale = {1.5f, 2.0f, 0.75f};

    const auto snapshot = scene.createSnapshot();
    scene.createEntity("Temporary");
    check(scene.restoreSnapshot(snapshot), "restore scene snapshot");
    check(scene.entities().size() == 1 && scene.exists(player), "snapshot restores entity set");
    auto duplicateIdSnapshot = snapshot;
    duplicateIdSnapshot.entities.push_back(duplicateIdSnapshot.entities.front());
    check(!scene.restoreSnapshot(duplicateIdSnapshot), "reject snapshots with duplicate entity IDs");
    check(scene.exists(player) && scene.entities().size() == 1, "invalid snapshot leaves scene unchanged");
    check(!scene.exists(snapshot.nextId), "snapshot removes entities created after capture");

    const fs::path sceneFile = testDir / "roundtrip.aige";
    check(scene.saveToFile(sceneFile.string()), "save scene to file");

    Scene loaded;
    check(loaded.loadFromFile(sceneFile.string()), "load saved version 2 scene");
    check(loaded.exists(player), "version 2 load preserves entity ID");
    check(loaded.name(player) && loaded.name(player)->value == "Hero", "version 2 load preserves entity name");
    const auto* loadedTransform = loaded.transform(player);
    check(loadedTransform &&
          near(loadedTransform->value.position.x, 3.0f) &&
          near(loadedTransform->value.position.y, 2.0f) &&
          near(loadedTransform->value.position.z, -5.0f), "version 2 load preserves position");
    check(loadedTransform &&
          near(loadedTransform->value.rotationEuler.y, 0.2f) &&
          near(loadedTransform->value.scale.x, 1.5f), "version 2 load preserves rotation and scale");

    const auto nextEntity = loaded.createEntity("After Load");
    check(nextEntity == snapshot.nextId, "version 2 load preserves next entity ID");

    const fs::path legacyFile = testDir / "legacy.aige";
    {
        std::ofstream legacy(legacyFile);
        legacy << "AIGE_SCENE 1\n";
        legacy << "1\n";
        legacy << "\"Legacy Entity\" 1 2 3 0 0 0 1 1 1\n";
    }
    Scene legacyScene;
    check(legacyScene.loadFromFile(legacyFile.string()), "load legacy version 1 scene");
    check(legacyScene.entities().size() == 1 &&
          legacyScene.name(legacyScene.entities().front())->value == "Legacy Entity",
          "legacy version 1 scene restores entity data");

    const fs::path invalidFile = testDir / "invalid.aige";
    {
        std::ofstream invalid(invalidFile);
        invalid << "AIGE_SCENE 2\n";
        invalid << "2 1\n";
        invalid << "1 \"Broken\" 0 0 0 0 0 0 0 1 1\n";
    }
    const auto preservedId = loaded.entities().front();
    const auto preservedName = loaded.name(preservedId)->value;
    check(!loaded.loadFromFile(invalidFile.string()), "reject invalid scene data");
    check(loaded.exists(preservedId) && loaded.name(preservedId)->value == preservedName,
          "failed load leaves current scene unchanged");

    fs::remove_all(testDir, ec);
    if (failures != 0) {
        std::cerr << failures << " scene test(s) failed.\n";
        return 1;
    }
    std::cout << "All scene tests passed.\n";
    return 0;
}
