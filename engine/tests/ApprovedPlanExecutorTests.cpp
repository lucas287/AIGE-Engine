#include "aige/ai/ApprovedPlanExecutor.hpp"

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const char* label) {
    if (ok) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}
aige::ApprovedPlanAction action(const std::string& type, const std::string& target = {}) {
    aige::ApprovedPlanAction a; a.type=type; a.target=target; return a;
}
}
int main() {
    using namespace aige;
    Scene scene;
    const EntityId camera = scene.createEntity("Main Camera");
    CameraComponent oldCamera; oldCamera.primary=true;
    scene.setCamera(camera,oldCamera);
    scene.createEntity("Player");
    SceneSnapshot before; EntityId last=InvalidEntity; std::string error;

    std::vector<ApprovedPlanAction> actions;
    auto create=action("CREATE_ENTITY"); create.name="Generated Player"; actions.push_back(create);
    auto transform=action("SET_TRANSFORM","Generated Player");
    transform.hasPosition=true; transform.position=glm::vec3(3,4,5);
    transform.hasScale=true; transform.scale=glm::vec3(2); actions.push_back(transform);
    auto mesh=action("SET_MESH","Generated Player"); mesh.scriptPath="Models/player.obj"; actions.push_back(mesh);
    auto material=action("SET_MATERIAL","Generated Player");
    material.baseColor=glm::vec3(0.1f,0.2f,0.3f); material.roughness=0.4f; material.metallic=0.7f;
    actions.push_back(material);
    auto physics=action("SET_PHYSICS","Generated Player");
    physics.physicsMass=5; physics.physicsUseGravity=true; physics.physicsIsStatic=false;
    physics.physicsHalfExtents=glm::vec3(0.6f); actions.push_back(physics);
    auto cameraAction=action("SET_CAMERA","Generated Player");
    cameraAction.primaryCamera=true; cameraAction.fovDegrees=75; actions.push_back(cameraAction);
    auto light=action("SET_DIRECTIONAL_LIGHT","Generated Player");
    light.lightColor=glm::vec3(0.8f,0.9f,1.0f); light.lightIntensity=2.5f; actions.push_back(light);
    auto script=action("ATTACH_LUA_SCRIPT","Generated Player"); script.scriptPath="Scripts/player.lua"; actions.push_back(script);

    check(applyApprovedPlanActions(scene,actions,before,last,error),
          "apply a complete validated entity component batch");
    check(last!=InvalidEntity && scene.exists(last) && scene.name(last)->value=="Generated Player",
          "return the id of the last created entity");
    check(scene.transform(last)->value.position==glm::vec3(3,4,5) &&
          scene.transform(last)->value.scale==glm::vec3(2),
          "apply position and scale");
    check(scene.mesh(last) && scene.mesh(last)->assetId=="Models/player.obj",
          "apply mesh reference");
    check(scene.material(last) && scene.material(last)->metallic==0.7f,
          "apply material values");
    check(scene.physics(last) && scene.physics(last)->body.mass==5 &&
          scene.physics(last)->collider.halfExtents==glm::vec3(0.6f),
          "apply physics settings");
    check(scene.camera(last) && scene.camera(last)->primary &&
          scene.camera(camera) && !scene.camera(camera)->primary,
          "enforce a single primary camera");
    check(scene.directionalLight(last) && scene.directionalLight(last)->intensity==2.5f,
          "apply directional light");
    const EntityId generatedPlayer = last;
    auto healthAction = action("SET_HEALTH", "Generated Player");
    healthAction.healthCurrent = 80.0f;
    healthAction.healthMaximum = 125.0f;
    check(applyApprovedPlanActions(scene, {healthAction}, before, last, error) &&
          scene.health(generatedPlayer) && scene.health(generatedPlayer)->current == 80.0f &&
          scene.health(generatedPlayer)->maximum == 125.0f,
          "approved plan creates and configures a health component");
    const auto healthScenePath = std::filesystem::temp_directory_path() /
        "aige_approved_plan_health_roundtrip.aige";
    Scene reloadedHealthScene;
    check(scene.saveToFile(healthScenePath.string()) &&
          reloadedHealthScene.loadFromFile(healthScenePath.string()) &&
          reloadedHealthScene.health(generatedPlayer) &&
          reloadedHealthScene.health(generatedPlayer)->current == 80.0f &&
          reloadedHealthScene.health(generatedPlayer)->maximum == 125.0f,
          "persist generated health components through scene save and reload");
    std::error_code healthCleanupError;
    std::filesystem::remove(healthScenePath, healthCleanupError);
    check(scene.script(generatedPlayer) && scene.script(generatedPlayer)->assetPath=="Scripts/player.lua",
          "attach Lua script component");

    const auto stable=scene.createSnapshot();
    std::vector<ApprovedPlanAction> missingTarget;
    auto missingCreate=action("CREATE_ENTITY"); missingCreate.name="Should Not Exist";
    missingTarget.push_back(missingCreate);
    missingTarget.push_back(action("SET_TRANSFORM","Missing Target"));
    check(!validateApprovedPlanTargets(scene,missingTarget,error) &&
          error.find("inexistente")!=std::string::npos,
          "preflight missing targets without mutating the scene");

    std::vector<ApprovedPlanAction> invalid;
    auto first=action("CREATE_ENTITY"); first.name="Should Not Exist"; invalid.push_back(first);
    auto invalidMaterial=action("SET_MATERIAL","Should Not Exist");
    invalidMaterial.baseColor=glm::vec3(2.0f,0.2f,0.3f);
    invalid.push_back(invalidMaterial);
    check(!applyApprovedPlanActions(scene,invalid,before,last,error) &&
          error.find("material")!=std::string::npos,
          "reject an invalid component after an earlier mutation");
    bool leakedEntity=false;
    for (const EntityId id : scene.entities()) {
        const NameComponent* entityName=scene.name(id);
        if (entityName && entityName->value=="Should Not Exist") leakedEntity=true;
    }
    check(scene.createSnapshot().entities.size()==stable.entities.size() &&
          scene.exists(generatedPlayer) && !leakedEntity,
          "roll back the entire scene after a mid-batch failure");

    std::vector<ApprovedPlanAction> duplicate;
    auto duplicateCreate=action("CREATE_ENTITY"); duplicateCreate.name="Player"; duplicate.push_back(duplicateCreate);
    check(!applyApprovedPlanActions(scene,duplicate,before,last,error) &&
          error.find("duplicado")!=std::string::npos,
          "reject a duplicate entity name");

    Scene interactionScene;
    interactionScene.createEntity("Chest");
    auto interaction = action("SET_INTERACTABLE", "Chest");
    interaction.interactableEnabled = true;
    interaction.interactablePrompt = "Open chest";
    interaction.interactableMaxDistance = 2.5f;
    check(applyApprovedPlanActions(interactionScene, {interaction}, before, last, error) &&
          interactionScene.interactable(1) && interactionScene.interactable(1)->enabled &&
          interactionScene.interactable(1)->prompt == "Open chest" &&
          interactionScene.interactable(1)->maxDistance == 2.5f,
          "approved plan creates and configures an interactable component");

    Scene ambiguous;
    ambiguous.createEntity("Twin"); ambiguous.createEntity("Twin");
    std::vector<ApprovedPlanAction> ambiguousTarget{action("SET_TRANSFORM","Twin")};
    check(!applyApprovedPlanActions(ambiguous,ambiguousTarget,before,last,error) &&
          error.find("ambiguo")!=std::string::npos,
          "reject ambiguous pre-existing target names");

    const auto runFootprintPlacement = [&](float obstacleX, float obstacleY, bool obstacleStatic,
                                           bool expectSuccess, const char* label) {
        Scene placementScene;
        const EntityId ground = placementScene.createEntity("Ground");
        TerrainComponent terrain;
        terrain.width = 5; terrain.depth = 5; terrain.cellSize = 1.0f;
        terrain.origin = glm::vec2(-2.0f);
        terrain.samples.assign(25, 0.0f);
        placementScene.setTerrain(ground, terrain);

        const EntityId structure = placementScene.createEntity("Structure");
        PhysicsComponent structurePhysics;
        structurePhysics.body.isStatic = true;
        structurePhysics.body.useGravity = false;
        placementScene.setPhysics(structure, structurePhysics);

        const EntityId obstacle = placementScene.createEntity("Obstacle");
        placementScene.transform(obstacle)->value.position =
            glm::vec3(obstacleX, obstacleY, 0.0f);
        PhysicsComponent obstaclePhysics;
        obstaclePhysics.body.isStatic = obstacleStatic;
        obstaclePhysics.body.useGravity = false;
        placementScene.setPhysics(obstacle, obstaclePhysics);

        auto place = action("SET_TRANSFORM", "Structure");
        place.hasPosition = true;
        place.position = glm::vec3(0.0f);
        place.terrainTarget = "Ground";
        place.hasTerrainFootprint = true;
        place.terrainFootprintHalfWidth = 0.5f;
        place.terrainFootprintHalfDepth = 0.5f;
        place.terrainMaxSlopeDegrees = 45.0f;
        place.terrainMaxHeightVariation = 1.0f;
        const glm::vec3 originalPosition = placementScene.transform(structure)->value.position;
        const bool applied = applyApprovedPlanActions(placementScene, {place}, before, last, error);
        check(applied == expectSuccess, label);
        if (!expectSuccess) {
            check(error.find("colisor estatico") != std::string::npos &&
                  placementScene.transform(structure)->value.position == originalPosition,
                  "reject overlapping construction and roll back its transform");
        }
    };
    runFootprintPlacement(0.75f, 0.0f, true, false,
                          "reject construction overlapping a static collider");
    runFootprintPlacement(1.0f, 0.0f, true, true,
                          "allow construction footprints that only touch a static collider");
    runFootprintPlacement(0.0f, 3.0f, true, true,
                          "ignore static colliders separated vertically");
    runFootprintPlacement(0.0f, 0.0f, false, true,
                          "ignore dynamic colliders during static construction placement");

    {
        Scene autoScene;
        const EntityId ground = autoScene.createEntity("Ground");
        TerrainComponent terrain;
        terrain.width = 11; terrain.depth = 11; terrain.cellSize = 1.0f;
        terrain.origin = glm::vec2(-5.0f);
        terrain.samples.assign(121, 0.0f);
        autoScene.setTerrain(ground, terrain);
        const EntityId structure = autoScene.createEntity("AutoHouse");
        const EntityId obstacle = autoScene.createEntity("Tree");
        autoScene.transform(obstacle)->value.position = glm::vec3(0.0f);
        PhysicsComponent obstaclePhysics;
        obstaclePhysics.body.isStatic = true;
        obstaclePhysics.body.useGravity = false;
        autoScene.setPhysics(obstacle, obstaclePhysics);

        auto place = action("SET_TRANSFORM", "AutoHouse");
        place.hasPosition = true;
        place.position = glm::vec3(0.0f);
        place.terrainTarget = "Ground";
        place.hasTerrainFootprint = true;
        place.terrainFootprintHalfWidth = 0.4f;
        place.terrainFootprintHalfDepth = 0.4f;
        place.terrainMaxSlopeDegrees = 20.0f;
        place.terrainMaxHeightVariation = 0.2f;
        place.autoPlaceOnTerrain = true;
        place.placementSearchRadius = 3.0f;
        place.placementGridSpacing = 1.0f;
        place.placementClearance = 0.0f;
        place.placementCandidateBudget = 64;
        check(applyApprovedPlanActions(autoScene, {place}, before, last, error),
              "auto placement searches for a free position on the referenced terrain");
        check(autoScene.transform(structure)->value.position == glm::vec3(-1.0f, 0.0f, -1.0f),
              "auto placement applies the first deterministic free terrain candidate");

        auto blocked = place;
        blocked.placementSearchRadius = 0.0f;
        const glm::vec3 beforeBlocked = autoScene.transform(structure)->value.position;
        PhysicsComponent wallPhysics;
        wallPhysics.body.isStatic = true;
        wallPhysics.body.useGravity = false;
        const EntityId wall = autoScene.createEntity("BlockingWall");
        autoScene.transform(wall)->value.position = glm::vec3(-1.0f, 0.0f, -1.0f);
        wallPhysics.collider.halfExtents = glm::vec3(5.0f);
        autoScene.setPhysics(wall, wallPhysics);
        check(!applyApprovedPlanActions(autoScene, {blocked}, before, last, error) &&
              error.find("static_collider_blocked") != std::string::npos &&
              autoScene.transform(structure)->value.position == beforeBlocked,
              "failed auto placement reports the solver reason and rolls back scene state");
    }

    if (failures) return 1;
    std::cout << "All approved-plan executor tests passed.\n";
    return 0;
}
