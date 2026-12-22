#include "aige/scene/Scene.hpp"
#include "aige/terrain/Heightfield.hpp"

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
    check(scene.setMesh(player, "Models/hero.obj"), "assign relative mesh asset path");
    check(scene.mesh(player) && scene.mesh(player)->assetId == "Models/hero.obj" && scene.mesh(player)->visible, "mesh defaults to visible");
    check(scene.setMeshVisible(player, false) && !scene.mesh(player)->visible,
          "hide mesh without removing its component");
    check(scene.setMeshVisible(player, true) && scene.mesh(player)->visible,
          "show hidden mesh again");
    check(!scene.setMesh(player, "../outside.obj"), "reject mesh path traversal");
    check(!scene.setMesh(player, "C:/outside.obj"), "reject absolute mesh path");
    check(!scene.setMesh(999999, "Models/missing.obj"), "reject mesh assignment to missing entity");
    aige::MaterialComponent playerMaterial;
    playerMaterial.baseColor = {0.2f, 0.4f, 0.8f};
    playerMaterial.roughness = 0.25f;
    playerMaterial.metallic = 0.7f;
    playerMaterial.texturePath = "Textures/hero_diffuse.png";
    check(scene.setMaterial(player, playerMaterial), "assign valid material properties");
    aige::MaterialComponent invalidMaterial;
    invalidMaterial.baseColor = {2.0f, 0.0f, 0.0f};
    check(!scene.setMaterial(player, invalidMaterial), "reject out-of-range material color");
    aige::MaterialComponent invalidTextureMaterial = playerMaterial;
    invalidTextureMaterial.texturePath = "../outside.png";
    check(!scene.setMaterial(player, invalidTextureMaterial), "reject material texture path traversal");

    aige::ScriptComponent playerScript;
    playerScript.assetPath = "Scripts/player.lua";
    playerScript.enabled = false;
    check(scene.setScript(player, playerScript), "assign relative Lua script component");
    check(scene.script(player) && !scene.script(player)->enabled,
          "read Lua script component state");
    check(!scene.setScript(player, aige::ScriptComponent{"../outside.lua", true}),
          "reject script path traversal");
    check(!scene.setScript(player, aige::ScriptComponent{"C:/outside.lua", true}),
          "reject absolute Lua script path");
    check(!scene.setScript(player, aige::ScriptComponent{"Scripts/player.txt", true}),
          "reject non-Lua script asset");

    const auto duplicatedPlayer = scene.duplicateEntity(player, "Hero Copy");
    check(duplicatedPlayer != aige::InvalidEntity, "duplicate existing entity");
    const auto* duplicatedTransform = scene.transform(duplicatedPlayer);
    check(duplicatedTransform &&
          near(duplicatedTransform->value.position.x, 3.0f) &&
          near(duplicatedTransform->value.scale.y, 2.0f), "duplicate preserves transform");
    check(scene.mesh(duplicatedPlayer) &&
          scene.mesh(duplicatedPlayer)->assetId == "Models/hero.obj" &&
          scene.mesh(duplicatedPlayer)->visible, "duplicate preserves mesh asset and visibility");
    check(scene.setMeshVisible(duplicatedPlayer, false) && !scene.mesh(duplicatedPlayer)->visible,
          "duplicate mesh visibility is independent from source");
    check(scene.material(duplicatedPlayer) &&
          near(scene.material(duplicatedPlayer)->baseColor.g, 0.4f) &&
          near(scene.material(duplicatedPlayer)->metallic, 0.7f) &&
          scene.material(duplicatedPlayer)->texturePath == "Textures/hero_diffuse.png",
          "duplicate preserves material and texture");
    check(scene.script(duplicatedPlayer) &&
          scene.script(duplicatedPlayer)->assetPath == "Scripts/player.lua" &&
          !scene.script(duplicatedPlayer)->enabled,
          "duplicate preserves script component and enabled state");

    aige::MaterialComponent independentMaterial = *scene.material(duplicatedPlayer);
    independentMaterial.baseColor = {0.9f, 0.1f, 0.1f};
    check(scene.setMaterial(duplicatedPlayer, independentMaterial) &&
          near(scene.material(player)->baseColor.r, 0.2f),
          "duplicated material is independent from source");
    scene.transform(duplicatedPlayer)->value.position.x = 9.0f;
    check(near(scene.transform(player)->value.position.x, 3.0f),
          "duplicated transform is independent from source");

    const auto plainEntity = scene.createEntity("Plain");
    const auto plainCopy = scene.duplicateEntity(plainEntity, "Plain Copy");
    check(plainCopy != aige::InvalidEntity && !scene.mesh(plainCopy) &&
          !scene.material(plainCopy), "duplicate entity without optional components");
    check(scene.duplicateEntity(999999, "Invalid Copy") == aige::InvalidEntity,
          "reject duplication of missing entity");
    check(scene.duplicateEntity(player, "   ") == aige::InvalidEntity,
          "reject duplicate with invalid name");

    aige::CameraComponent cameraSettings;
    cameraSettings.verticalFovDegrees = 75.0f;
    cameraSettings.nearPlane = 0.2f;
    cameraSettings.farPlane = 500.0f;
    cameraSettings.primary = true;
    check(scene.setCamera(player, cameraSettings), "assign valid camera component");
    aige::CameraComponent invalidCamera = cameraSettings;
    invalidCamera.farPlane = invalidCamera.nearPlane;
    check(!scene.setCamera(player, invalidCamera), "reject invalid camera clipping planes");
    aige::DirectionalLightComponent sun;
    sun.color = {1.0f, 0.9f, 0.7f};
    sun.intensity = 2.5f;
    check(scene.setDirectionalLight(player, sun), "assign valid directional light component");
    aige::DirectionalLightComponent invalidLight = sun;
    invalidLight.intensity = 101.0f;
    check(!scene.setDirectionalLight(player, invalidLight), "reject excessive directional light intensity");

    aige::PhysicsComponent playerPhysics;
    playerPhysics.collider.halfExtents = {0.6f, 1.0f, 0.4f};
    playerPhysics.body.mass = 3.5f;
    playerPhysics.body.restitution = 0.35f;
    playerPhysics.body.velocity = {1.0f, 2.0f, 3.0f};
    playerPhysics.body.useGravity = false;
    playerPhysics.isRamp = true;
    playerPhysics.body.isStatic = true;
    playerPhysics.rampRiseAxis = aige::RampAxis::Z;
    playerPhysics.rampRisesTowardPositive = false;
    check(scene.setPhysics(player, playerPhysics), "assign valid physics component");
    aige::PhysicsComponent invalidPhysics = playerPhysics;
    invalidPhysics.collider.halfExtents.x = -1.0f;
    check(!scene.setPhysics(player, invalidPhysics), "reject invalid physics collider dimensions");
    aige::PhysicsComponent invalidRamp = playerPhysics;
    invalidRamp.body.isStatic = false;
    check(!scene.setPhysics(player, invalidRamp), "reject dynamic ramp colliders");

    aige::TerrainComponent terrainData;
    terrainData.width = 3;
    terrainData.depth = 2;
    terrainData.cellSize = 2.0f;
    terrainData.origin = {-4.0f, 7.0f};
    terrainData.samples = {0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f};
    check(scene.setTerrain(player, terrainData), "assign valid terrain component");
    aige::TerrainComponent invalidTerrain = terrainData;
    invalidTerrain.samples.pop_back();
    check(!scene.setTerrain(player, invalidTerrain), "reject terrain with mismatched sample count");
    invalidTerrain = terrainData;
    invalidTerrain.samples[0] = std::numeric_limits<float>::quiet_NaN();
    check(!scene.setTerrain(player, invalidTerrain), "reject non-finite terrain sample");
    const auto terrainCopyEntity = scene.duplicateEntity(player, "Terrain Copy");
    check(terrainCopyEntity != aige::InvalidEntity && scene.terrain(terrainCopyEntity) &&
          scene.terrain(terrainCopyEntity)->samples.size() == terrainData.samples.size() &&
          near(scene.terrain(terrainCopyEntity)->samples[2], 2.0f),
          "duplicate preserves independent terrain component data");

    aige::InteractableComponent interactable;
    interactable.prompt = "Open chest";
    interactable.maxDistance = 2.5f;
    check(scene.setInteractable(player, interactable), "assign valid interactable component");
    aige::InteractableComponent invalidInteractable = interactable;
    invalidInteractable.maxDistance = 0.0f;
    check(!scene.setInteractable(player, invalidInteractable), "reject zero interactable distance");
    invalidInteractable = interactable;
    invalidInteractable.prompt = "   ";
    check(!scene.setInteractable(player, invalidInteractable), "reject blank interaction prompt");
    const auto harvestedResource = scene.createEntity("Harvested Resource");
    aige::InteractableComponent harvestedInteraction{false, "Gather wood", 3.0f};
    check(scene.setInteractable(harvestedResource, harvestedInteraction),
          "store a disabled harvested resource interaction state");

    aige::HealthComponent playerHealth;
    playerHealth.current = 65.0f;
    playerHealth.maximum = 125.0f;
    check(scene.setHealth(player, playerHealth), "assign valid health component");
    aige::HealthComponent invalidHealth = playerHealth;
    invalidHealth.current = 130.0f;
    check(!scene.setHealth(player, invalidHealth), "reject health above maximum");
    invalidHealth = playerHealth;
    invalidHealth.maximum = std::numeric_limits<float>::infinity();
    check(!scene.setHealth(player, invalidHealth), "reject non-finite maximum health");
    const auto healthCopy = scene.duplicateEntity(player, "Health Copy");
    check(healthCopy != aige::InvalidEntity && scene.health(healthCopy) &&
          near(scene.health(healthCopy)->current, 65.0f) &&
          near(scene.health(healthCopy)->maximum, 125.0f),
          "duplicate preserves health component values");
    check(scene.destroyEntity(healthCopy) && !scene.health(healthCopy),
          "destroying an entity removes its health component");

    aige::InventoryComponent playerInventory;
    playerInventory.stacks = {{"wood", 12}, {"stone", 4}};
    check(scene.setInventory(player, playerInventory), "assign valid inventory component");
    aige::InventoryComponent invalidInventory = playerInventory;
    invalidInventory.stacks.push_back({"wood", 1});
    check(!scene.setInventory(player, invalidInventory), "reject duplicate inventory item identifiers");
    invalidInventory = playerInventory;
    invalidInventory.stacks[0].quantity = 10000;
    check(!scene.setInventory(player, invalidInventory), "reject inventory stack quantity above limit");

    const auto snapshot = scene.createSnapshot();
    scene.createEntity("Temporary");
    check(scene.restoreSnapshot(snapshot), "restore scene snapshot");
    check(scene.interactable(player) && scene.interactable(player)->prompt == "Open chest" &&
          near(scene.interactable(player)->maxDistance, 2.5f),
          "snapshot preserves interaction prompt and range");
    check(scene.interactable(harvestedResource) &&
          !scene.interactable(harvestedResource)->enabled,
          "snapshot preserves a harvested resource's disabled interaction state");
    check(scene.inventory(player) && scene.inventory(player)->stacks.size() == 2 &&
          scene.inventory(player)->stacks[0].itemId == "wood" && scene.inventory(player)->stacks[0].quantity == 12,
          "snapshot preserves inventory item stacks");
    check(scene.health(player) && near(scene.health(player)->current, 65.0f) &&
          near(scene.health(player)->maximum, 125.0f), "snapshot preserves health state");
    check(scene.entities().size() == snapshot.entities.size() && scene.exists(player) &&
          scene.exists(duplicatedPlayer), "snapshot restores entity set including duplicated entity");
    check(scene.mesh(duplicatedPlayer) && !scene.mesh(duplicatedPlayer)->visible,
          "snapshot restores hidden mesh state independently");
    auto duplicateIdSnapshot = snapshot;
    duplicateIdSnapshot.entities.push_back(duplicateIdSnapshot.entities.front());
    check(!scene.restoreSnapshot(duplicateIdSnapshot), "reject snapshots with duplicate entity IDs");
    check(scene.exists(player) && scene.exists(duplicatedPlayer) &&
          scene.entities().size() == snapshot.entities.size(), "invalid snapshot leaves scene unchanged");
    check(scene.mesh(player) && scene.mesh(player)->assetId == "Models/hero.obj" &&
          scene.mesh(player)->visible, "snapshot restores mesh component visibility");
    check(scene.material(player) && near(scene.material(player)->baseColor.b, 0.8f) &&
          near(scene.material(player)->metallic, 0.7f) &&
          scene.material(player)->texturePath == "Textures/hero_diffuse.png", "snapshot restores material component and texture path");
    check(scene.physics(player) && near(scene.physics(player)->body.mass, 3.5f) &&
          !scene.physics(player)->body.useGravity && scene.physics(player)->isRamp &&
           scene.physics(player)->rampRiseAxis == aige::RampAxis::Z &&
           !scene.physics(player)->rampRisesTowardPositive,
          "snapshot restores physics component");
    check(scene.script(player) && scene.script(player)->assetPath == "Scripts/player.lua" &&
          !scene.script(player)->enabled,
          "snapshot restores Lua script component");
    check(scene.camera(player) && near(scene.camera(player)->verticalFovDegrees, 75.0f) &&
          scene.camera(player)->primary, "snapshot restores camera component");
    check(scene.directionalLight(player) && near(scene.directionalLight(player)->intensity, 2.5f) &&
          near(scene.directionalLight(player)->color.g, 0.9f), "snapshot restores directional light component");
    check(scene.terrain(player) && scene.terrain(player)->width == 3 &&
          scene.terrain(player)->depth == 2 && near(scene.terrain(player)->cellSize, 2.0f) &&
          near(scene.terrain(player)->samples[5], 5.0f), "snapshot restores terrain samples and layout");
    check(!scene.exists(snapshot.nextId), "snapshot removes entities created after capture");

    const fs::path sceneFile = testDir / "roundtrip.aige";
    check(scene.setMeshVisible(player, false), "hide mesh before scene serialization");
    check(scene.saveToFile(sceneFile.string()), "save scene to file");

    Scene loaded;
    check(loaded.loadFromFile(sceneFile.string()), "load saved scene with physics data");
    check(loaded.exists(player), "version 3 load preserves entity ID");
    check(loaded.name(player) && loaded.name(player)->value == "Hero", "version 3 load preserves entity name");
    const auto* loadedTransform = loaded.transform(player);
    check(loadedTransform &&
          near(loadedTransform->value.position.x, 3.0f) &&
          near(loadedTransform->value.position.y, 2.0f) &&
          near(loadedTransform->value.position.z, -5.0f), "version 3 load preserves position");
    check(loadedTransform &&
          near(loadedTransform->value.rotationEuler.y, 0.2f) &&
          near(loadedTransform->value.scale.x, 1.5f), "version 3 load preserves rotation and scale");

    check(loaded.mesh(player) && loaded.mesh(player)->assetId == "Models/hero.obj" &&
          !loaded.mesh(player)->visible, "version 14 load preserves hidden mesh state");
    check(loaded.material(player) && near(loaded.material(player)->baseColor.r, 0.2f) &&
          near(loaded.material(player)->roughness, 0.25f) && near(loaded.material(player)->metallic, 0.7f),
          "version 4 load preserves material properties");

    check(loaded.physics(player) && near(loaded.physics(player)->body.mass, 3.5f) &&
          near(loaded.physics(player)->body.restitution, 0.35f) &&
          near(loaded.physics(player)->collider.halfExtents.x, 0.6f) &&
          !loaded.physics(player)->body.useGravity &&
          near(loaded.physics(player)->body.velocity.y, 2.0f),
          "scene file roundtrip preserves rigid-body and collider settings");
    check(loaded.script(player) && loaded.script(player)->assetPath == "Scripts/player.lua" &&
          !loaded.script(player)->enabled,
          "scene file roundtrip preserves Lua script component");
    check(loaded.camera(player) && near(loaded.camera(player)->verticalFovDegrees, 75.0f) &&
          near(loaded.camera(player)->farPlane, 500.0f) && loaded.camera(player)->primary,
          "scene file roundtrip preserves camera component");
    check(loaded.directionalLight(player) && near(loaded.directionalLight(player)->intensity, 2.5f) &&
          near(loaded.directionalLight(player)->color.r, 1.0f),
          "scene file roundtrip preserves directional light component");
    check(loaded.health(player) && near(loaded.health(player)->current, 65.0f) &&
          near(loaded.health(player)->maximum, 125.0f), "scene file roundtrip preserves health state");
    check(loaded.interactable(player) && loaded.interactable(player)->enabled &&
          loaded.interactable(player)->prompt == "Open chest" &&
          near(loaded.interactable(player)->maxDistance, 2.5f),
          "scene file roundtrip preserves interaction settings");
    check(loaded.interactable(harvestedResource) &&
          !loaded.interactable(harvestedResource)->enabled,
          "scene file roundtrip preserves the harvested resource disabled state");
    check(loaded.terrain(player) && loaded.terrain(player)->width == 3 &&
          loaded.terrain(player)->depth == 2 && near(loaded.terrain(player)->cellSize, 2.0f) &&
          near(loaded.terrain(player)->origin.x, -4.0f) &&
          near(loaded.terrain(player)->origin.y, 7.0f) &&
          loaded.terrain(player)->samples.size() == 6 &&
          near(loaded.terrain(player)->samples[4], 4.0f),
          "scene file roundtrip preserves terrain geometry data");

    const auto nextEntity = loaded.createEntity("After Load");
    check(nextEntity == snapshot.nextId, "version 3 load preserves next entity ID");

    const fs::path version2File = testDir / "version2.aige";
    {
        std::ofstream version2(version2File);
        version2 << "AIGE_SCENE 2\n";
        version2 << "2 1\n";
        version2 << "1 \"Version Two\" 0 0 0 0 0 0 1 1 1\n";
    }
    const fs::path version9File = testDir / "version9.aige";
    {
        std::ofstream version9(version9File);
        version9 << "AIGE_SCENE 9\n";
        version9 << "2 1\n";
        version9 << "1 \"Version Nine\" 0 0 0 0 0 0 1 1 1 \"\" 0 0 0 0 0\n";
    }
    Scene version9Scene;
    check(version9Scene.loadFromFile(version9File.string()), "load legacy version 9 scene");
    check(version9Scene.entities().size() == 1 && !version9Scene.terrain(version9Scene.entities().front()),
          "version 9 scene loads without terrain data");

    Scene version2Scene;
    check(version2Scene.loadFromFile(version2File.string()), "load legacy version 2 scene");
    check(version2Scene.entities().size() == 1 && !version2Scene.mesh(version2Scene.entities().front()),
          "version 2 scene loads without a mesh component");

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
