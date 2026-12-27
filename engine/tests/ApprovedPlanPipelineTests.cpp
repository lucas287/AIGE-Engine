#include "aige/ai/ApprovedPlanDocument.hpp"
#include "aige/ai/ApprovedPlanExecutor.hpp"
#include "aige/terrain/Heightfield.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool condition, const char* label) {
    if (condition) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.0001f; }

std::string validPlan() {
    return
        "AIGE_APPROVED_PLAN_V1\n"
        "task-0123456789abcdef0123456789abcdef\n"
        "12\n"
        "CREATE_SCENE\tPlayableDemo\n"
        "CREATE_ENTITY\tPlayer\n"
        "SET_TRANSFORM\tPlayer\t1\t2\t3\t\t\t\t1\t1\t1\n"
        "SET_MESH\tPlayer\tModels/player.obj\n"
        "SET_MATERIAL\tPlayer\t0.4\t0.5\t0.6\t0.35\t0.2\n"
        "SET_PHYSICS\tPlayer\t5\t0.1\t1\t0\t0.5\t1\t0.5\n"
        "SET_CAMERA\tPlayer\t75\t0.1\t500\t1\n"
        "SET_DIRECTIONAL_LIGHT\tPlayer\t1\t0.9\t0.8\t2\n"
        "ATTACH_LUA_SCRIPT\tPlayer\tScripts/player.lua\n"
        "CREATE_TERRAIN\tWorldTerrain\t33\t33\t1\t42\t3\t0.08\t4\t10\t0\t-5\n"
        "CREATE_ENTITY\tOakTree\n"
        "SET_TRANSFORM\tOakTree\t12\t0.5\t-5\t\t\t\t1\t1\t1\tWorldTerrain\n";
}
}

int main() {
    namespace fs = std::filesystem;
    using namespace aige;

    std::string taskId, error;
    std::vector<ApprovedPlanAction> actions;
    std::istringstream input(validPlan());
    check(readApprovedPlanDocument(input, taskId, actions, error),
          "parse a complete playable-scene plan");
    check(taskId == "task-0123456789abcdef0123456789abcdef" &&
          actions.size() == 12 && actions.front().type == "CREATE_SCENE",
          "preserve task identity and ordered scene actions");

    Scene scene;
    check(validateApprovedPlanTargets(scene, actions, error),
          "preflight all planned entity references before mutation");

    SceneSnapshot before;
    EntityId lastCreated = InvalidEntity;
    check(applyApprovedPlanActions(scene, actions, before, lastCreated, error),
          "execute parsed plan against a fresh scene");
    EntityId playerEntity = InvalidEntity;
    for (EntityId id : scene.entities()) {
        const auto* entityName = scene.name(id);
        if (entityName && entityName->value == "Player") playerEntity = id;
    }
    check(playerEntity != InvalidEntity && scene.exists(playerEntity),
          "create and resolve the planned player entity");

    const auto* transform = scene.transform(playerEntity);
    check(transform && transform->value.position == glm::vec3(1, 2, 3),
          "apply player transform");
    check(scene.mesh(playerEntity) &&
          scene.mesh(playerEntity)->assetId == "Models/player.obj",
          "apply relative mesh reference");
    check(scene.material(playerEntity) &&
          near(scene.material(playerEntity)->roughness, 0.35f) &&
          near(scene.material(playerEntity)->metallic, 0.2f),
          "apply material properties");
    check(scene.physics(playerEntity) &&
          near(scene.physics(playerEntity)->body.mass, 5.0f) &&
          scene.physics(playerEntity)->body.useGravity &&
          !scene.physics(playerEntity)->body.isStatic,
          "apply dynamic physics configuration");
    check(scene.camera(playerEntity) && scene.camera(playerEntity)->primary &&
          near(scene.camera(playerEntity)->verticalFovDegrees, 75.0f),
          "apply primary camera configuration");
    check(scene.directionalLight(playerEntity) &&
          near(scene.directionalLight(playerEntity)->intensity, 2.0f),
          "apply directional light configuration");
    check(scene.script(playerEntity) &&
          scene.script(playerEntity)->assetPath == "Scripts/player.lua",
          "attach the planned Lua controller");
    EntityId terrainEntity = InvalidEntity;
    for (EntityId id : scene.entities()) {
        const auto* entityName = scene.name(id);
        if (entityName && entityName->value == "WorldTerrain") terrainEntity = id;
    }
    check(terrainEntity != InvalidEntity && scene.terrain(terrainEntity) &&
          scene.terrain(terrainEntity)->width == 33 &&
          scene.terrain(terrainEntity)->depth == 33 &&
          scene.transform(terrainEntity)->value.position == glm::vec3(10,0,-5),
          "generate and position terrain from the approved plan");
    EntityId treeEntity = InvalidEntity;
    for (EntityId id : scene.entities()) {
        const auto* entityName = scene.name(id);
        if (entityName && entityName->value == "OakTree") treeEntity = id;
    }
    Heightfield expectedTerrain;
    const auto* terrainData = scene.terrain(terrainEntity);
    float expectedHeight = 0.0f;
    const bool expectedSample = Heightfield::fromSamples(terrainData->width, terrainData->depth,
        terrainData->cellSize, terrainData->origin, terrainData->samples, expectedTerrain) &&
        expectedTerrain.sampleHeight(2.0f, 0.0f, expectedHeight);
    check(treeEntity != InvalidEntity && expectedSample && scene.transform(treeEntity) &&
          near(scene.transform(treeEntity)->value.position.y, expectedHeight + 0.5f),
          "snap generated tree to sampled terrain height plus clearance");


    // Exercise the real serialized 21-field AUTO action through document parsing
    // and native scene execution, rather than testing the parser and solver separately.
    Scene autoPlacementScene;
    const EntityId blocker = autoPlacementScene.createEntity("Blocker");
    PhysicsComponent blockerPhysics;
    blockerPhysics.body.isStatic = true;
    blockerPhysics.body.useGravity = false;
    check(autoPlacementScene.setPhysics(blocker, blockerPhysics),
          "prepare a static obstacle for serialized auto-placement");
    autoPlacementScene.transform(blocker)->value.position = glm::vec3(0.0f);

    const std::string autoPlacementPlan =
        "AIGE_APPROVED_PLAN_V1\\n"
        "task-abcdef0123456789abcdef0123456789\\n"
        "3\\n"
        "CREATE_TERRAIN\\tAutoGround\\t5\\t5\\t1\\t7\\t1\\t0.08\\t0\\t0\\t0\\t0\\n"
        "CREATE_ENTITY\\tAutoStructure\\n"
        "SET_TRANSFORM\\tAutoStructure\\t0\\t0\\t0\\t\\t\\t\\t1\\t1\\t1\\tAutoGround\\t0.4\\t0.4\\t45\\t1\\tAUTO\\t2\\t1\\t0\\t32\\n";
    std::istringstream autoPlacementInput(autoPlacementPlan);
    std::string autoTaskId, autoError;
    std::vector<ApprovedPlanAction> autoActions;
    check(readApprovedPlanDocument(autoPlacementInput, autoTaskId, autoActions, autoError) &&
          autoActions.size() == 3 && autoActions.back().autoTerrainPlacement,
          "parse the serialized native AUTO placement action from approved.plan");
    check(validateApprovedPlanTargets(autoPlacementScene, autoActions, autoError),
          "preflight serialized AUTO placement targets");
    SceneSnapshot autoBefore;
    EntityId autoLastCreated = InvalidEntity;
    check(applyApprovedPlanActions(autoPlacementScene, autoActions, autoBefore,
                                   autoLastCreated, autoError),
          "execute serialized AUTO placement through the native plan pipeline");
    EntityId autoStructure = InvalidEntity;
    for (const EntityId id : autoPlacementScene.entities()) {
        const auto* name = autoPlacementScene.name(id);
        if (name && name->value == "AutoStructure") autoStructure = id;
    }
    check(autoStructure != InvalidEntity && autoPlacementScene.transform(autoStructure) &&
          near(autoPlacementScene.transform(autoStructure)->value.position.x, -1.0f) &&
          near(autoPlacementScene.transform(autoStructure)->value.position.z, -1.0f),
          "native pipeline relocates the structure to the deterministic free terrain cell");

    const fs::path testRoot =
        fs::temp_directory_path() / "AIGE_ApprovedPlanPipelineTests";
    std::error_code fsError;
    fs::remove_all(testRoot, fsError);
    fsError.clear();
    fs::create_directories(testRoot, fsError);
    check(!fsError, "create isolated scene persistence directory");

    const fs::path scenePath = testRoot / "PlayableDemo.aige";
    check(scene.saveToFile(scenePath.string()),
          "persist the generated scene to an AIGE scene file");

    Scene reopened;
    check(reopened.loadFromFile(scenePath.string()),
          "reopen the generated scene from disk");
    check(reopened.entities().size() == 3,
          "reopened scene contains the expected entity count");
    EntityId reopenedPlayer = InvalidEntity;
    EntityId reopenedTerrain = InvalidEntity;
    for (EntityId id : reopened.entities()) {
        const auto* entityName = reopened.name(id);
        if (entityName && entityName->value == "Player") reopenedPlayer = id;
        if (entityName && entityName->value == "WorldTerrain") reopenedTerrain = id;
    }
    check(reopenedPlayer != InvalidEntity &&
          reopened.name(reopenedPlayer) &&
          reopened.name(reopenedPlayer)->value == "Player",
          "reopened scene preserves player identity");
    check(reopened.transform(reopenedPlayer) &&
          reopened.transform(reopenedPlayer)->value.position == glm::vec3(1, 2, 3),
          "reopened scene preserves transform");
    check(reopened.mesh(reopenedPlayer) &&
          reopened.mesh(reopenedPlayer)->assetId == "Models/player.obj" &&
          reopened.material(reopenedPlayer) &&
          near(reopened.material(reopenedPlayer)->metallic, 0.2f),
          "reopened scene preserves mesh and material");
    check(reopened.physics(reopenedPlayer) &&
          near(reopened.physics(reopenedPlayer)->body.mass, 5.0f) &&
          reopened.physics(reopenedPlayer)->body.useGravity,
          "reopened scene preserves physics");
    check(reopened.camera(reopenedPlayer) &&
          reopened.camera(reopenedPlayer)->primary &&
          reopened.directionalLight(reopenedPlayer) &&
          near(reopened.directionalLight(reopenedPlayer)->intensity, 2.0f),
          "reopened scene preserves camera and lighting");
    check(reopened.script(reopenedPlayer) &&
          reopened.script(reopenedPlayer)->assetPath == "Scripts/player.lua",
          "reopened scene preserves Lua attachment");
    check(reopenedTerrain != InvalidEntity && reopened.terrain(reopenedTerrain) &&
          reopened.terrain(reopenedTerrain)->samples.size() == 1089 &&
          reopened.transform(reopenedTerrain)->value.position == glm::vec3(10,0,-5),
          "reopened scene preserves generated terrain data and transform");
    EntityId reopenedTree = InvalidEntity;
    for (EntityId id : reopened.entities()) {
        const auto* entityName = reopened.name(id);
        if (entityName && entityName->value == "OakTree") reopenedTree = id;
    }
    check(reopenedTree != InvalidEntity && reopened.transform(reopenedTree) &&
          treeEntity != InvalidEntity &&
          near(reopened.transform(reopenedTree)->value.position.y,
               scene.transform(treeEntity)->value.position.y),
          "persist terrain-adjusted object placement");

    const std::size_t stableEntityCount = reopened.entities().size();
    std::istringstream malformed(validPlan() + "UNDECLARED_EXTRA_RECORD\n");
    std::vector<ApprovedPlanAction> rejectedActions;
    std::string rejectedTask, rejectedError;
    check(!readApprovedPlanDocument(malformed, rejectedTask,
                                    rejectedActions, rejectedError) &&
          rejectedActions.empty(),
          "reject malformed trailing content before execution");
    check(reopened.entities().size() == stableEntityCount &&
          reopened.exists(reopenedPlayer),
          "rejected plan leaves the persisted scene unchanged");

    fs::remove_all(testRoot, fsError);
    if (failures != 0) {
        std::cerr << failures << " pipeline test(s) failed.\n";
        return 1;
    }
    std::cout << "All approved-plan pipeline tests passed.\n";
    return 0;
}
