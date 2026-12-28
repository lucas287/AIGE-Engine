#include "aige/ai/ApprovedPlanDocument.hpp"
#include "aige/project/Project.hpp"
#include "aige/ai/ApprovedPlanExecutor.hpp"
#include "aige/ai/ApprovedPlanReceipt.hpp"
#include "aige/ai/ApprovedPlanCoordinator.hpp"
#include "aige/assets/ObjLoader.hpp"
#include "aige/physics/PhysicsWorld.hpp"
#include "aige/scripting/ScriptSystem.hpp"
#include "aige/scripting/LuaRuntime.hpp"
#include "aige/terrain/Heightfield.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#ifdef _WIN32
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {
int failures = 0;

void check(bool condition, const char* message) {
    if (condition) std::cout << "[PASS] " << message << '\n';
    else {
        std::cerr << "[FAIL] " << message << '\n';
        ++failures;
    }
}

int launchRunner(const std::string& executable, const std::string& projectRoot) {
    const char* arguments[] = { executable.c_str(), projectRoot.c_str(), "120", nullptr };
#ifdef _WIN32
    return static_cast<int>(_spawnv(_P_WAIT, executable.c_str(), arguments));
#else
    const pid_t child = fork();
    if (child < 0) return -1;
    if (child == 0) {
        execv(executable.c_str(), const_cast<char* const*>(arguments));
        _exit(127);
    }
    int status = 0;
    if (waitpid(child, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
#endif
}

bool writeBmp(const std::filesystem::path& path) {
    const std::array<std::uint8_t, 58> bytes = {
        0x42,0x4D, 0x3A,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x36,0x00,0x00,0x00,
        0x28,0x00,0x00,0x00, 0x01,0x00,0x00,0x00, 0x01,0x00,0x00,0x00,
        0x01,0x00, 0x18,0x00, 0x00,0x00,0x00,0x00, 0x04,0x00,0x00,0x00,
        0x13,0x0B,0x00,0x00, 0x13,0x0B,0x00,0x00, 0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00, 0x33,0x22,0x11,0x00
    };
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    std::ofstream output(path, std::ios::binary);
    if (!output) return false;
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    return output.good();
}

bool writeFile(const std::filesystem::path& path, const std::string& contents) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    std::ofstream output(path, std::ios::binary);
    if (!output) return false;
    output << contents;
    return output.good();
}

std::string playablePlan() {
    const std::filesystem::path fixturePath = std::filesystem::path(AIGE_SOURCE_DIR) /
        "engine" / "tests" / "fixtures" / "ai_playable_vertical_slice_v1.txt";
    std::ifstream fixture(fixturePath, std::ios::binary);
    if (!fixture) return {};
    std::string contents{
        std::istreambuf_iterator<char>(fixture),
        std::istreambuf_iterator<char>()};
    const std::string placeholder = "{{TASK_ID}}";
    const auto marker = contents.find(placeholder);
    if (marker == std::string::npos) return {};
    contents.replace(marker, placeholder.size(),
        "task-0123456789abcdef0123456789abcdef");
    return contents;

}

} // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc != 2) {
        std::cerr << "Expected path to aige_project_validation_runner.\n";
        return 2;
    }
    using namespace aige;

    const fs::path projectRoot = fs::temp_directory_path() / "AIGE_PlayableProjectIntegration";
    std::error_code filesystemError;
    fs::remove_all(projectRoot, filesystemError);
    filesystemError.clear();

    const fs::path assets = projectRoot / "Assets";
    const fs::path models = assets / "Models";
    const fs::path scenes = projectRoot / "Scenes";
    fs::create_directories(models, filesystemError);
    fs::create_directories(scenes, filesystemError);
    check(!filesystemError, "create isolated generated-project folders");

    Project project;
    std::string projectError;
    const bool projectCreated = Project::create(projectRoot, "PlayableIntegration", project, &projectError);
    check(projectCreated, "create a real AIGE project configuration for runner validation");
    Project reopenedProject;
    check(Project::open(projectRoot, reopenedProject, &projectError),
          "reopen the generated project from its initial project.aige configuration");
    check(reopenedProject.name() == "PlayableIntegration" &&
          reopenedProject.defaultScene() == "Scenes/Main.aige" &&
          reopenedProject.rootPath() == fs::absolute(projectRoot).lexically_normal() &&
          fs::is_directory(reopenedProject.assetsPath()) &&
          fs::is_directory(reopenedProject.scenesPath()) &&
          fs::is_directory(reopenedProject.scriptsPath()),
          "new project starts with Main.aige and preserves its identity and standard directories");

    const std::string cubeObj =
        "v -0.5 -0.5 -0.5\n"
        "v 0.5 -0.5 -0.5\n"
        "v 0.5 0.5 -0.5\n"
        "v -0.5 0.5 -0.5\n"
        "v -0.5 -0.5 0.5\n"
        "v 0.5 -0.5 0.5\n"
        "v 0.5 0.5 0.5\n"
        "v -0.5 0.5 0.5\n"
        "f 1 2 3 4\n"
        "f 5 8 7 6\n"
        "f 1 5 6 2\n"
        "f 2 6 7 3\n"
        "f 3 7 8 4\n"
        "f 5 1 4 8\n";
    const std::string floorObj =
        "v -5 0 -5\n"
        "v 5 0 -5\n"
        "v 5 0 5\n"
        "v -5 0 5\n"
        "f 1 2 3 4\n";
    check(writeFile(models / "player.obj", cubeObj) &&
          writeFile(models / "floor.obj", floorObj),
          "write generated OBJ model files into the project Assets folder");

    const fs::path controllerSource = fs::path(AIGE_SOURCE_DIR) /
        "engine" / "scripts" / "character_controller.lua";
    std::ifstream controllerInput(controllerSource, std::ios::binary);
    const std::string controller{
        std::istreambuf_iterator<char>(controllerInput),
        std::istreambuf_iterator<char>()};
    check(controllerInput.good() || controllerInput.eof(),
          "read the production AIGE character controller");
    check(!controller.empty() &&
          writeFile(assets / "character_controller.lua", controller),
          "copy the production Lua controller into the generated project");
    const fs::path cameraSource = fs::path(AIGE_SOURCE_DIR) /
        "engine" / "scripts" / "third_person_camera.lua";
    std::ifstream cameraInput(cameraSource, std::ios::binary);
    const std::string cameraController{
        std::istreambuf_iterator<char>(cameraInput),
        std::istreambuf_iterator<char>()};
    check(cameraInput.good() || cameraInput.eof(),
          "read the production first-/third-person camera controller");
    check(!cameraController.empty() &&
          writeFile(assets / "camera_controller.lua", cameraController),
          "copy the production camera controller into the generated project");

    const fs::path aiDirectory = projectRoot / ".aige" / "ai";
    const fs::path approvedPlanPath = aiDirectory / "approved.plan";
    const fs::path processingPlanPath = aiDirectory / "approved.plan.processing";
    const fs::path receiptPath = aiDirectory / "last_result.txt";
    const std::string originalPlan = playablePlan();
    check(!originalPlan.empty() && writeFile(approvedPlanPath, originalPlan),
          "persist the complete approved AI plan in the project queue");

    const ApprovedPlanPreparation prepared = prepareApprovedPlan(projectRoot);
    check(prepared.status == ApprovedPlanPrepareStatus::Ready &&
          prepared.claimedContents == originalPlan &&
          !fs::exists(approvedPlanPath) && fs::is_regular_file(processingPlanPath),
          "production coordinator claims and parses the exact approved plan before execution");

    std::string taskId = prepared.taskId;
    std::string error;
    std::vector<ApprovedPlanAction> actions = prepared.actions;
    check(!taskId.empty() && !actions.empty(),
          "production coordinator returns the ordered parsed AI playable-project plan");
    check(actions.size() == 18 && taskId == "task-0123456789abcdef0123456789abcdef",
          "preserve the complete ordered build plan");

    // The native preflight must reject forward references before any scene mutation.
    std::vector<ApprovedPlanAction> forwardEntityActions(2);
    forwardEntityActions[0].type = "SET_TRANSFORM";
    forwardEntityActions[0].target = "FutureEntity";
    forwardEntityActions[0].hasPosition = true;
    forwardEntityActions[1].type = "CREATE_ENTITY";
    forwardEntityActions[1].name = "FutureEntity";
    Scene forwardEntityScene;
    check(!validateApprovedPlanTargets(forwardEntityScene, forwardEntityActions, error),
          "native preflight rejects entity references declared later in the plan");

    std::vector<ApprovedPlanAction> forwardTerrainActions(3);
    forwardTerrainActions[0].type = "CREATE_ENTITY";
    forwardTerrainActions[0].name = "Player";
    forwardTerrainActions[1].type = "SET_TRANSFORM";
    forwardTerrainActions[1].target = "Player";
    forwardTerrainActions[1].terrainTarget = "FutureTerrain";
    forwardTerrainActions[2].type = "CREATE_TERRAIN";
    forwardTerrainActions[2].name = "FutureTerrain";
    Scene forwardTerrainScene;
    check(!validateApprovedPlanTargets(forwardTerrainScene, forwardTerrainActions, error),
          "native preflight rejects terrain references declared later in the plan");

    std::vector<ApprovedPlanAction> wrongTerrainTypeActions(3);
    wrongTerrainTypeActions[0].type = "CREATE_ENTITY";
    wrongTerrainTypeActions[0].name = "Player";
    wrongTerrainTypeActions[1].type = "CREATE_ENTITY";
    wrongTerrainTypeActions[1].name = "NotTerrain";
    wrongTerrainTypeActions[2].type = "SET_TRANSFORM";
    wrongTerrainTypeActions[2].target = "Player";
    wrongTerrainTypeActions[2].terrainTarget = "NotTerrain";
    Scene wrongTerrainTypeScene;
    check(!validateApprovedPlanTargets(wrongTerrainTypeScene, wrongTerrainTypeActions, error),
          "native preflight rejects regular entities used as terrain references");

    std::vector<ApprovedPlanAction> orderedTerrainActions(3);
    orderedTerrainActions[0].type = "CREATE_ENTITY";
    orderedTerrainActions[0].name = "Player";
    orderedTerrainActions[1].type = "CREATE_TERRAIN";
    orderedTerrainActions[1].name = "WorldTerrain";
    orderedTerrainActions[2].type = "SET_TRANSFORM";
    orderedTerrainActions[2].target = "Player";
    orderedTerrainActions[2].terrainTarget = "WorldTerrain";
    Scene orderedTerrainScene;
    check(validateApprovedPlanTargets(orderedTerrainScene, orderedTerrainActions, error),
          "native preflight accepts entity and terrain references created earlier in order");

    // Mirror the editor's project-bound asset checks before applying the plan.
    for (const auto& action : actions) {
        if (action.type != "SET_MESH" && action.type != "ATTACH_LUA_SCRIPT") continue;
        const fs::path relative(action.scriptPath);
        const fs::path candidate = (assets / relative).lexically_normal();
        const auto relativeCheck = candidate.lexically_relative(assets);
        const bool contained = !relativeCheck.empty() && !relativeCheck.is_absolute() &&
            std::none_of(relativeCheck.begin(), relativeCheck.end(),
                [](const fs::path& part) { return part == ".."; });
        check(contained && fs::is_regular_file(candidate),
              "resolve each generated mesh and script inside Assets");
    }

    check(approvedPlanDefinesCamera(actions),
          "approved plan declares its own camera instead of relying on the editor default");
    check(approvedPlanDefinesDirectionalLight(actions),
          "approved plan declares its own directional light instead of relying on the editor default");

    Scene generatedScene;
    addDefaultSceneRigForApprovedPlan(generatedScene, actions);
    check(generatedScene.entities().empty(),
          "editor bootstrap adds no default rig entities when the plan supplies camera and light");

    std::vector<ApprovedPlanAction> minimalPlan(1);
    minimalPlan[0].type = "CREATE_SCENE";
    Scene defaultRigScene;
    addDefaultSceneRigForApprovedPlan(defaultRigScene, minimalPlan);
    bool foundDefaultCamera = false;
    bool foundDefaultLight = false;
    for (const EntityId id : defaultRigScene.entities()) {
        const NameComponent* name = defaultRigScene.name(id);
        if (!name) continue;
        if (name->value == "Main Camera")
            foundDefaultCamera = defaultRigScene.camera(id) &&
                defaultRigScene.camera(id)->primary;
        if (name->value == "Directional Light")
            foundDefaultLight = defaultRigScene.directionalLight(id) != nullptr;
    }
    check(foundDefaultCamera && foundDefaultLight,
          "editor bootstrap still supplies camera and light when the plan omits both");

    check(validateApprovedPlanTargets(generatedScene, actions, error),
          "validate all generated entity references before scene mutation");
    SceneSnapshot before;
    EntityId lastCreated = InvalidEntity;
    check(applyApprovedPlanActions(generatedScene, actions, before, lastCreated, error),
          "execute the approved AI plan against a new scene");
    check(generatedScene.entities().size() == 6,
          "create terrain, floor, player, wall, camera, and light entities");

    const fs::path scenePath = scenes / "PlayableDemo.aige";
    check(generatedScene.saveToFile(scenePath.string()),
          "save the generated playable scene to disk");

    Project projectAfterSceneSave;
    const bool reopenedBeforeStartupUpdate =
        Project::open(projectRoot / Project::ConfigFileName, projectAfterSceneSave, &projectError);
    const bool startupSceneUpdated = reopenedBeforeStartupUpdate &&
        projectAfterSceneSave.setDefaultScene("Scenes/PlayableDemo.aige") &&
        projectAfterSceneSave.save(&projectError);
    check(startupSceneUpdated,
          "switch the project startup scene to the newly generated playable scene");

    Project projectAfterSceneSaveAndConfigUpdate;
    const bool reopenedAfterSceneSave =
        Project::open(projectRoot / Project::ConfigFileName,
                      projectAfterSceneSaveAndConfigUpdate, &projectError);
    check(reopenedAfterSceneSave &&
          projectAfterSceneSaveAndConfigUpdate.defaultScene() == "Scenes/PlayableDemo.aige",
          "reopen the project and confirm the generated scene remains the startup scene");

    check(completeApprovedPlan(prepared, projectRoot, error) &&
          approvedPlanReceiptMatches(receiptPath, taskId, actions.size(), prepared.contentSha256) &&
          !fs::exists(processingPlanPath),
          "production coordinator publishes success only after scene and project persistence");
    Scene defaultSceneAfterReopen;
    const bool loadedConfiguredDefaultScene = reopenedAfterSceneSave &&
        defaultSceneAfterReopen.loadFromFile(
            (projectAfterSceneSaveAndConfigUpdate.rootPath() /
             projectAfterSceneSaveAndConfigUpdate.defaultScene()).string());
    check(loadedConfiguredDefaultScene &&
          defaultSceneAfterReopen.entities().size() == 6,
          "load the configured default scene through the reopened project and preserve all entities");

    Scene runtimeScene;
    check(runtimeScene.loadFromFile(scenePath.string()),
          "reopen the generated scene from disk");
    check(runtimeScene.entities().size() == 6,
          "reopened scene preserves all generated entities");

    EntityId terrain = InvalidEntity;
    EntityId floor = InvalidEntity;
    EntityId player = InvalidEntity;
    EntityId wall = InvalidEntity;
    EntityId camera = InvalidEntity;
    EntityId sun = InvalidEntity;
    for (const EntityId id : runtimeScene.entities()) {
        const auto* name = runtimeScene.name(id);
        if (!name) continue;
        if (name->value == "WorldTerrain") terrain = id;
        else if (name->value == "Floor") floor = id;
        else if (name->value == "Player") player = id;
        else if (name->value == "Wall") wall = id;
        else if (name->value == "Main Camera") camera = id;
        else if (name->value == "Sun") sun = id;
    }
    check(terrain != InvalidEntity && runtimeScene.terrain(terrain) &&
          floor != InvalidEntity && player != InvalidEntity &&
          wall != InvalidEntity && runtimeScene.physics(wall) &&
          runtimeScene.physics(wall)->body.isStatic && camera != InvalidEntity && sun != InvalidEntity,
          "resolve terrain and all generated gameplay entities after reload");
    check(camera != InvalidEntity && runtimeScene.camera(camera) &&
          runtimeScene.camera(camera)->primary &&
          sun != InvalidEntity && runtimeScene.directionalLight(sun),
          "reopened scene retains its primary camera and directional light");

    ObjMeshData playerMesh;
    ObjMeshData floorMesh;
    std::string meshError;
    const MeshComponent* playerMeshComponent = player != InvalidEntity
        ? runtimeScene.mesh(player) : nullptr;
    const MeshComponent* floorMeshComponent = floor != InvalidEntity
        ? runtimeScene.mesh(floor) : nullptr;
    check(playerMeshComponent &&
          ObjLoader::load(assets / playerMeshComponent->assetId, playerMesh, &meshError) &&
          !playerMesh.positions.empty() && !playerMesh.indices.empty(),
          "import the generated player OBJ through the production mesh loader");
    check(floorMeshComponent &&
          ObjLoader::load(assets / floorMeshComponent->assetId, floorMesh, &meshError) &&
          !floorMesh.positions.empty() && !floorMesh.indices.empty(),
          "import the generated floor OBJ through the production mesh loader");

    PhysicsWorld physics;
    const auto addSceneBody = [&](EntityId id) {
        const PhysicsComponent* component = runtimeScene.physics(id);
        if (!component) return false;
        const BoxCollider collider{component->collider.halfExtents};
        RigidBody body;
        body.mass = component->body.mass;
        body.restitution = component->body.restitution;
        body.velocity = component->body.velocity;
        body.useGravity = component->body.useGravity;
        body.isStatic = component->body.isStatic;
        return physics.addBoxBody(id, collider, body);
    };
    check(player != InvalidEntity && addSceneBody(player) && wall != InvalidEntity &&
          addSceneBody(wall),
          "build generated player and static wall collision bodies from scene components");
    for (int frame = 0; frame < 300; ++frame)
        physics.step(runtimeScene, 1.0f / 60.0f);
    check(terrain != InvalidEntity && physics.isGrounded(runtimeScene, player) &&
          runtimeScene.transform(player)->value.position.y < 5.0f,
          "generated player falls onto and is supported by procedural terrain");

    ScriptSystem scripts;
    check(player != InvalidEntity && runtimeScene.script(player) &&
          camera != InvalidEntity && runtimeScene.script(camera) &&
          scripts.start(runtimeScene, assets.string(), &physics) &&
          scripts.activeScriptCount() == 2,
          "start both generated player and camera Lua controllers in the runtime");
    scripts.setKeyDown("W", true);
    scripts.update(runtimeScene, 0.1f);
    check(scripts.lastError().empty(),
          "execute the generated player and camera OnUpdate callbacks without Lua errors");
    auto* playerTransform = runtimeScene.transform(player);
    check(playerTransform && std::abs(playerTransform->value.position.z + 0.5f) < 0.002f,
          "generated player responds to W by moving forward on negative Z");
    scripts.setKeyDown("W", false);
    scripts.update(runtimeScene, 0.016f);

    // Exercise the actual production camera script, not a no-op test double.
    scripts.setKeyDown("V", true);
    scripts.update(runtimeScene, 1.0f / 60.0f);
    check(runtimeScene.mesh(player) && !runtimeScene.mesh(player)->visible,
          "V switches to first person and hides only the player mesh");
    const auto* firstPersonCamera = runtimeScene.transform(camera);
    check(firstPersonCamera && playerTransform &&
          std::abs(firstPersonCamera->value.position.y -
                   (playerTransform->value.position.y + 1.65f)) < 0.002f,
          "first-person camera follows the player's head height");
    scripts.addMouseDelta(50.0f, 0.0f);
    scripts.update(runtimeScene, 1.0f / 60.0f);
    const auto* firstPersonPlayerTransform = runtimeScene.transform(player);
    const auto* firstPersonCameraTransform = runtimeScene.transform(camera);
    check(firstPersonPlayerTransform && firstPersonCameraTransform &&
          std::abs(firstPersonCameraTransform->value.rotationEuler.y - 0.2f) < 0.002f &&
          std::abs(firstPersonPlayerTransform->value.rotationEuler.y - 0.2f) < 0.002f,
          "first-person mouse look rotates the camera and synchronizes player yaw");
    scripts.setKeyDown("V", false);
    scripts.update(runtimeScene, 1.0f / 60.0f);
    scripts.setKeyDown("V", true);
    scripts.update(runtimeScene, 1.0f / 60.0f);
    check(runtimeScene.mesh(player) && runtimeScene.mesh(player)->visible,
          "V switches back to third person and restores the player mesh");
    scripts.setKeyDown("V", false);
    scripts.update(runtimeScene, 1.0f / 60.0f);

    // Cardinal movement checks use a neutral facing. The preceding first-person
    // mouse-look assertion deliberately turns the player, so reset its yaw before
    // asserting world-axis deltas; gameplay movement itself remains facing-relative.
    playerTransform = runtimeScene.transform(player);
    if (playerTransform) playerTransform->value.rotationEuler.y = 0.0f;

    const float afterForwardZ = playerTransform ? playerTransform->value.position.z : 0.0f;
    scripts.setKeyDown("S", true);
    scripts.update(runtimeScene, 0.1f);
    check(playerTransform && std::abs(playerTransform->value.position.z - afterForwardZ - 0.5f) < 0.002f,
          "generated player responds to S by moving backward on positive Z");
    scripts.setKeyDown("S", false);
    scripts.update(runtimeScene, 0.016f);

    const float beforeLeftX = playerTransform ? playerTransform->value.position.x : 0.0f;
    scripts.setKeyDown("A", true);
    scripts.update(runtimeScene, 0.1f);
    check(playerTransform && std::abs(playerTransform->value.position.x - beforeLeftX + 0.5f) < 0.002f,
          "generated player responds to A by moving left on negative X");
    scripts.setKeyDown("A", false);
    scripts.update(runtimeScene, 0.016f);

    const float beforeRightX = playerTransform ? playerTransform->value.position.x : 0.0f;
    scripts.setKeyDown("D", true);
    scripts.update(runtimeScene, 0.1f);
    check(playerTransform && std::abs(playerTransform->value.position.x - beforeRightX - 0.5f) < 0.002f,
          "generated player responds to D by moving right on positive X");
    scripts.setKeyDown("D", false);
    scripts.update(runtimeScene, 0.016f);

    const float beforeDiagonalX = playerTransform ? playerTransform->value.position.x : 0.0f;
    const float beforeDiagonalZ = playerTransform ? playerTransform->value.position.z : 0.0f;
    scripts.setKeyDown("W", true);
    scripts.setKeyDown("D", true);
    scripts.update(runtimeScene, 0.1f);
    check(playerTransform &&
          std::abs(playerTransform->value.position.x - beforeDiagonalX - 0.353553f) < 0.002f &&
          std::abs(playerTransform->value.position.z - beforeDiagonalZ + 0.353553f) < 0.002f,
          "diagonal player movement is normalized instead of moving faster");
    scripts.setKeyDown("W", false);
    scripts.setKeyDown("D", false);
    scripts.update(runtimeScene, 0.016f);

    const float groundedY = playerTransform ? playerTransform->value.position.y : 0.0f;
    RigidBody* playerBody = physics.rigidBody(player);
    // Keep the sprint assertion away from the wall so collision response
    // cannot cap the expected movement distance.
    if (playerTransform) playerTransform->value.position = {0.0f, groundedY, 0.0f};
    if (playerBody) playerBody->velocity = glm::vec3(0.0f);
    const float beforeSprintZ = playerTransform ? playerTransform->value.position.z : 0.0f;
    scripts.setKeyDown("W", true);
    scripts.setKeyDown("Left Shift", true);
    scripts.update(runtimeScene, 0.1f);
    check(playerTransform && std::abs(playerTransform->value.position.z - beforeSprintZ + 0.8f) < 0.002f,
          "sprint action increases generated player movement speed");
    scripts.setKeyDown("W", false);
    scripts.setKeyDown("Left Shift", false);
    scripts.update(runtimeScene, 0.016f);

    scripts.setKeyDown("Space", true);
    scripts.update(runtimeScene, 0.016f);
    check(playerBody && playerBody->velocity.y > 0.0f,
          "generated player controller triggers a physics-backed jump");
    scripts.setKeyDown("Space", false);
    scripts.update(runtimeScene, 0.016f);
    for (int frame = 0; frame < 120; ++frame)
        physics.step(runtimeScene, 1.0f / 60.0f);
    check(physics.isGrounded(runtimeScene, player) && playerTransform &&
          std::abs(playerTransform->value.position.y - groundedY) < 0.05f,
          "generated player lands back on procedural terrain after jumping");

    // Reset the player to a clear approach and drive the production Lua
    // controller repeatedly into the generated static wall.
    if (playerTransform) playerTransform->value.position = {0.0f, groundedY, 0.0f};
    if (playerBody) playerBody->velocity = glm::vec3(0.0f);
    scripts.setKeyDown("W", true);
    for (int frame = 0; frame < 10; ++frame) scripts.update(runtimeScene, 0.1f);
    scripts.setKeyDown("W", false);
    scripts.update(runtimeScene, 0.016f);
    check(playerTransform && playerTransform->value.position.z > -1.01f &&
          playerTransform->value.position.z < -0.9f,
          "generated player controller stops at a generated static wall without passing through");
    scripts.stop();
    check(!scripts.isRunning() && scripts.activeScriptCount() == 0,
          "stop the generated gameplay session cleanly");

    const std::string runnerPath = fs::absolute(argv[1]).string();
    const int runnerExitCode = launchRunner(runnerPath, fs::absolute(projectRoot).string());
    check(runnerExitCode == 0,
          "actual project validation runner accepts the generated playable project");

    // Exercise the runner's negative contract against persisted project variants.
    // Each variant is copied from the same valid generated project, then one
    // required gameplay capability is removed before the real process is launched.
    const auto expectRunnerRejection = [&](const std::string& variantName,
                                           const auto& mutateScene,
                                           const char* assertion) {
        const fs::path variantRoot = projectRoot.parent_path() /
            ("AIGE_PlayableProject_" + variantName);
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        if (copyError) {
            check(false, assertion);
            return;
        }
        Scene variantScene;
        const fs::path variantScenePath = variantRoot / "Scenes" / "PlayableDemo.aige";
        const bool loaded = variantScene.loadFromFile(variantScenePath.string());
        const bool mutated = loaded && mutateScene(variantScene);
        const bool saved = mutated && variantScene.saveToFile(variantScenePath.string());
        const int exitCode = saved
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : 0;
        check(saved && exitCode == 1, assertion);
        fs::remove_all(variantRoot, copyError);
    };

    const auto expectRunnerAcceptance = [&](const std::string& variantName,
                                            const auto& mutateScene,
                                            const char* assertion) {
        const fs::path variantRoot = projectRoot.parent_path() /
            ("AIGE_PlayableProject_" + variantName);
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        if (copyError) {
            check(false, assertion);
            return;
        }
        Scene variantScene;
        const fs::path variantScenePath = variantRoot / "Scenes" / "PlayableDemo.aige";
        const bool loaded = variantScene.loadFromFile(variantScenePath.string());
        const bool mutated = loaded && mutateScene(variantScene);
        const bool saved = mutated && variantScene.saveToFile(variantScenePath.string());
        const int exitCode = saved
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : -1;
        check(saved && exitCode == 0, assertion);
        fs::remove_all(variantRoot, copyError);
    };

    expectRunnerAcceptance("StaticZeroMass",
        [](Scene& scene) {
            for (const EntityId id : scene.entities()) {
                const auto* name = scene.name(id);
                const auto* component = scene.physics(id);
                if (!name || name->value != "Wall" || !component || !component->body.isStatic)
                    continue;
                PhysicsComponent updated = *component;
                updated.body.mass = 0.0f;
                return scene.setPhysics(id, updated);
            }
            return false;
        },
        "actual runner accepts a static physics body with zero mass");

    expectRunnerRejection("MissingPlayerMeshComponent",
        [](Scene& scene) {
            for (const EntityId id : scene.entities()) {
                const auto* name = scene.name(id);
                if (name && name->value == "Player") return scene.setMesh(id, "");
            }
            return false;
        },
        "actual runner rejects a Player without a mesh component");

    expectRunnerRejection("MissingPlayerPhysics",
        [](Scene& scene) {
            for (const EntityId id : scene.entities()) {
                const auto* name = scene.name(id);
                if (name && name->value == "Player") return scene.removePhysics(id);
            }
            return false;
        },
        "actual runner rejects a Player without dynamic physics");

    expectRunnerRejection("MissingMaterialTexture",
        [](Scene& scene) {
            for (const EntityId id : scene.entities()) {
                const auto* name = scene.name(id);
                if (!name || name->value != "Player") continue;
                MaterialComponent material;
                material.texturePath = "Textures/player.png";
                return scene.setMaterial(id, material);
            }
            return false;
        },
        "actual runner rejects a referenced material texture that is missing");

    Scene texturePathGuard;
    const EntityId textureGuardEntity = texturePathGuard.createEntity("TexturePathGuard");
    MaterialComponent escapingTexture;
    escapingTexture.texturePath = "../outside.png";
    check(textureGuardEntity != InvalidEntity &&
          !texturePathGuard.setMaterial(textureGuardEntity, escapingTexture),
          "scene rejects material texture paths that escape Assets");

    expectRunnerRejection("MissingPrimaryCamera",
        [](Scene& scene) {
            for (const EntityId id : scene.entities()) {
                const auto* cameraComponent = scene.camera(id);
                if (cameraComponent && cameraComponent->primary) return scene.removeCamera(id);
            }
            return false;
        },
        "actual runner rejects a project without a primary camera");

    expectRunnerRejection("DuplicatePrimaryCameras",
        [](Scene& scene) {
            const EntityId duplicate = scene.createEntity("Duplicate Primary Camera");
            CameraComponent camera;
            camera.primary = true;
            return duplicate != InvalidEntity && scene.setCamera(duplicate, camera);
        },
        "actual runner rejects a project with more than one primary camera");

    expectRunnerRejection("MissingDirectionalLight",
        [](Scene& scene) {
            for (const EntityId id : scene.entities()) {
                if (scene.directionalLight(id)) return scene.removeDirectionalLight(id);
            }
            return false;
        },
        "actual runner rejects a project without directional lighting");

    expectRunnerRejection("MissingGroundSupport",
        [](Scene& scene) {
            for (const EntityId id : scene.entities()) {
                const auto* name = scene.name(id);
                if (name && name->value == "WorldTerrain") return scene.destroyEntity(id);
            }
            return false;
        },
        "actual runner rejects a project where the Player cannot become grounded");

    const auto expectPersistedPhysicsRejection = [&](const std::string& variantName,
                                                       const std::string& validFields,
                                                       const std::string& invalidFields,
                                                       const char* assertion) {
        const fs::path variantRoot = projectRoot.parent_path() /
            ("AIGE_PlayableProject_" + variantName);
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        if (copyError) {
            check(false, assertion);
            return;
        }

        const fs::path variantScenePath = variantRoot / "Scenes" / "PlayableDemo.aige";
        std::ifstream input(variantScenePath, std::ios::binary);
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(input, line)) lines.push_back(line);
        bool mutated = false;
        for (std::string& sceneLine : lines) {
            if (sceneLine.find("\"Player\"") == std::string::npos) continue;
            const std::size_t field = sceneLine.find(validFields);
            if (field == std::string::npos) break;
            sceneLine.replace(field, validFields.size(), invalidFields);
            mutated = true;
            break;
        }
        input.close();

        bool saved = mutated;
        if (saved) {
            std::ofstream output(variantScenePath, std::ios::binary | std::ios::trunc);
            saved = static_cast<bool>(output);
            for (const std::string& sceneLine : lines) output << sceneLine << '\n';
            saved = saved && output.good();
        }
        const int exitCode = saved
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : 0;
        check(saved && exitCode == 1, assertion);
        fs::remove_all(variantRoot, copyError);
    };

    // A saved project must not pass validation when a referenced Lua asset
    // disappears after generation. This exercises script resolution at the
    // runner boundary, not only the editor's pre-apply asset checks.
    {
        const fs::path variantRoot = projectRoot.parent_path() /
            "AIGE_PlayableProject_MissingPlayerScript";
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        const fs::path missingScript = variantRoot / "Assets" / "character_controller.lua";
        const bool copied = !copyError;
        std::error_code removeError;
        const bool removed = copied && fs::remove(missingScript, removeError) && !removeError;
        const int exitCode = removed
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : 0;
        check(removed && exitCode == 1,
              "actual runner rejects a project whose referenced Player Lua script is missing");
        fs::remove_all(variantRoot, copyError);
    }

    // A generated project's mesh references must remain resolvable when the
    // saved project is reopened by the standalone validation runner.
    {
        const fs::path variantRoot = projectRoot.parent_path() /
            "AIGE_PlayableProject_MissingPlayerMesh";
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        const fs::path missingMesh = variantRoot / "Assets" / "Models" / "player.obj";
        std::error_code removeError;
        const bool removed = !copyError && fs::remove(missingMesh, removeError) && !removeError;
        const int exitCode = removed
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : 0;
        check(removed && exitCode == 1,
              "actual runner rejects a project whose referenced Player mesh is missing");
        fs::remove_all(variantRoot, copyError);
    }

    // Existing files are not sufficient: every referenced OBJ must parse
    // into a usable triangle mesh through the production importer.
    {
        const fs::path variantRoot = projectRoot.parent_path() /
            "AIGE_PlayableProject_InvalidPlayerMesh";
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        const fs::path invalidMesh = variantRoot / "Assets" / "Models" / "player.obj";
        const bool written = !copyError &&
            writeFile(invalidMesh, "v 0 0 0\nf 1 2 3\n");
        const int exitCode = written
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : 0;
        check(written && exitCode == 1,
              "actual runner rejects a referenced OBJ file that cannot produce a valid mesh");
        fs::remove_all(variantRoot, copyError);
    }

    // A present texture file must also decode successfully through the
    // production ImageLoader; filesystem existence alone is insufficient.
    {
        const fs::path variantRoot = projectRoot.parent_path() /
            "AIGE_PlayableProject_InvalidMaterialTexture";
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        const fs::path variantScenePath = variantRoot / "Scenes" / "PlayableDemo.aige";
        Scene variantScene;
        const bool loaded = !copyError && variantScene.loadFromFile(variantScenePath.string());
        EntityId playerId = InvalidEntity;
        if (loaded) {
            for (const EntityId id : variantScene.entities()) {
                const auto* name = variantScene.name(id);
                if (name && name->value == "Player") { playerId = id; break; }
            }
        }
        MaterialComponent material;
        material.texturePath = "Textures/player.png";
        const bool configured = playerId != InvalidEntity &&
            variantScene.setMaterial(playerId, material);
        const fs::path texturePath = variantRoot / "Assets" / "Textures" / "player.png";
        const bool written = configured && writeFile(texturePath, "not a valid image");
        const bool saved = written && variantScene.saveToFile(variantScenePath.string());
        const int exitCode = saved
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : 0;
        check(saved && exitCode == 1,
              "actual runner rejects a present but undecodable material texture");
        fs::remove_all(variantRoot, copyError);
    }

    // A valid image in Assets must be accepted, proving texture validation
    // does not reject supported image formats.
    {
        const fs::path variantRoot = projectRoot.parent_path() /
            "AIGE_PlayableProject_ValidMaterialTexture";
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        const fs::path variantScenePath = variantRoot / "Scenes" / "PlayableDemo.aige";
        Scene variantScene;
        const bool loaded = !copyError && variantScene.loadFromFile(variantScenePath.string());
        EntityId playerId = InvalidEntity;
        if (loaded) {
            for (const EntityId id : variantScene.entities()) {
                const auto* name = variantScene.name(id);
                if (name && name->value == "Player") { playerId = id; break; }
            }
        }
        MaterialComponent material;
        material.texturePath = "Textures/player.bmp";
        const bool configured = playerId != InvalidEntity &&
            variantScene.setMaterial(playerId, material);
        const bool written = configured &&
            writeBmp(variantRoot / "Assets" / "Textures" / "player.bmp");
        const bool saved = written && variantScene.saveToFile(variantScenePath.string());
        const int exitCode = saved
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : -1;
        check(saved && exitCode == 0,
              "actual runner accepts a valid supported material texture inside Assets");
        fs::remove_all(variantRoot, copyError);
    }

    // Scene::setPhysics intentionally rejects invalid components. To test the
    // runner's persisted-project boundary, corrupt only the serialized Player
    // physics fields after copying a valid, saved project.
    expectPersistedPhysicsRejection("InvalidPlayerMass",
        "0.5 0.5 0.5 1 ", "0.5 0.5 0.5 0 ",
        "actual runner rejects a persisted Player with non-positive dynamic mass");

    expectPersistedPhysicsRejection("InvalidPlayerCollider",
        "0.5 0.5 0.5 1 ", "0 0.5 0.5 1 ",
        "actual runner rejects a persisted Player with a zero-width collider");

    expectPersistedPhysicsRejection("InvalidPlayerRestitution",
        "0.5 0.5 0.5 1 0 ", "0.5 0.5 0.5 1 1.5 ",
        "actual runner rejects a persisted Player with restitution above the supported range");

    // A movement controller that never handles jump must not pass the
    // playable-project runner merely because cardinal movement works.
    {
        const fs::path variantRoot = projectRoot.parent_path() /
            "AIGE_PlayableProject_MissingJumpBehavior";
        std::error_code copyError;
        fs::remove_all(variantRoot, copyError);
        copyError.clear();
        fs::copy(projectRoot, variantRoot, fs::copy_options::recursive, copyError);
        const fs::path controllerPath = variantRoot / "Assets" / "character_controller.lua";
        std::ifstream input(controllerPath, std::ios::binary);
        std::string source{std::istreambuf_iterator<char>(input),
                           std::istreambuf_iterator<char>()};
        // Windows checkouts may use CRLF even though the fixture is authored
        // with LF. Normalize before matching so the regression really edits
        // the controller instead of silently skipping the negative test.
        source.erase(std::remove(source.begin(), source.end(), '\r'), source.end());
        const std::string jumpBlock =
            "    if input.was_action_pressed(\"jump\") then\n"
            "        physics.jump(7.0)\n"
            "    end\n";
        const auto jumpPosition = source.find(jumpBlock);
        const bool edited = !copyError && input.is_open() && !input.bad() &&
            jumpPosition != std::string::npos;
        if (edited) source.erase(jumpPosition, jumpBlock.size());
        const bool written = edited && writeFile(controllerPath, source);
        const int exitCode = written
            ? launchRunner(runnerPath, fs::absolute(variantRoot).string())
            : 0;
        check(written && exitCode == 1,
              "actual runner rejects a Player controller without jump behavior");
        fs::remove_all(variantRoot, copyError);
    }

    // Simulate a crash after receipt publication but before processing-marker
    // cleanup. The production coordinator must recover without replaying actions.
    check(writeFile(processingPlanPath, originalPlan),
          "simulate an interrupted completed claim with its original plan bytes");
    const ApprovedPlanPreparation recovered = prepareApprovedPlan(projectRoot);
    check(recovered.status == ApprovedPlanPrepareStatus::Recovered &&
          !fs::exists(processingPlanPath) &&
          approvedPlanReceiptMatches(receiptPath, taskId, actions.size(), prepared.contentSha256),
          "production coordinator recovers a matching receipt without replaying the plan");



    // Apply a second, survival-focused approved plan and run its attached
    // production Lua scripts together. Unlike ScriptSystemTests, this begins
    // with the same serialized protocol consumed by the native editor.
    {
        const fs::path survivalRoot = fs::temp_directory_path() / "AIGE_ApprovedSurvivalPlan";
        const fs::path survivalAssets = survivalRoot / "Assets";
        const fs::path survivalScenes = survivalRoot / "Scenes";
        const fs::path survivalModels = survivalAssets / "Models";
        std::error_code survivalError;
        fs::remove_all(survivalRoot, survivalError);
        survivalError.clear();
        fs::create_directories(survivalAssets, survivalError);
        fs::create_directories(survivalModels, survivalError);
        fs::create_directories(survivalScenes, survivalError);
        check(!survivalError, "create an isolated project for approved survival-plan execution");

        const fs::path productionScripts = fs::path(AIGE_SOURCE_DIR) / "engine" / "scripts";
        const auto readScript = [](const fs::path& path) {
            std::ifstream input(path, std::ios::binary);
            return std::string{std::istreambuf_iterator<char>(input),
                               std::istreambuf_iterator<char>()};
        };
        auto renameCallback = [](std::string source, const std::string& oldName,
                                 const std::string& newName) {
            const std::string needle = "function " + oldName;
            const std::string replacement = "function " + newName;
            std::size_t position = 0;
            while ((position = source.find(needle, position)) != std::string::npos) {
                source.replace(position, needle.size(), replacement);
                position += replacement.size();
            }
            return source;
        };
        const std::string melee = readScript(productionScripts / "melee_combat.lua");
        const std::string controller = readScript(productionScripts / "character_controller.lua");
        const std::string crafting = readScript(productionScripts / "crafting.lua");
        const std::string enemy = readScript(productionScripts / "enemy_chase.lua");
        const std::string pickup = readScript(productionScripts / "resource_pickup.lua");
        const std::string playerSource =
            renameCallback(renameCallback(melee, "OnStart()", "MeleeCombat_OnStart()"),
                           "OnUpdate(dt)", "MeleeCombat_OnUpdate(dt)") + "\n\n" +
            renameCallback(renameCallback(controller, "OnStart()", "CharacterController_OnStart()"),
                           "OnUpdate(dt)", "CharacterController_OnUpdate(dt)") + "\n\n" +
            crafting +
            "\nfunction OnStart()\n"
            "    MeleeCombat_OnStart()\n"
            "    CharacterController_OnStart()\n"
            "end\n"
            "function OnUpdate(dt)\n"
            "    CharacterController_OnUpdate(dt)\n"
            "    MeleeCombat_OnUpdate(dt)\n"
            "end\n";
        check(!playerSource.empty() && !enemy.empty() && !pickup.empty() &&
              writeFile(survivalModels / "player.obj", cubeObj) &&
              writeFile(survivalModels / "enemy.obj", cubeObj) &&
              writeFile(survivalAssets / "player_survival.lua", playerSource) &&
              writeFile(survivalAssets / "enemy_chase.lua", enemy) &&
              writeFile(survivalAssets / "resource_pickup.lua", pickup),
              "stage the production player, enemy and resource Lua scripts inside Assets");

        const fs::path survivalFixture = fs::path(AIGE_SOURCE_DIR) / "engine" / "tests" /
            "fixtures" / "ai_survival_vertical_slice_v1.txt";
        std::ifstream survivalPlanInput(survivalFixture, std::ios::binary);
        std::string survivalPlan{
            std::istreambuf_iterator<char>(survivalPlanInput),
            std::istreambuf_iterator<char>()};
        const std::string taskPlaceholder = "{{TASK_ID}}";
        const auto taskMarker = survivalPlan.find(taskPlaceholder);
        if (taskMarker != std::string::npos)
            survivalPlan.replace(taskMarker, taskPlaceholder.size(),
                "task-fedcba9876543210fedcba9876543210");
        std::string survivalTaskId;
        std::vector<ApprovedPlanAction> survivalActions;
        check(survivalPlanInput.good() || survivalPlanInput.eof(),
              "read the shared approved survival-plan fixture");
        std::istringstream survivalDocument(survivalPlan);
        check(readApprovedPlanDocument(survivalDocument, survivalTaskId,
                                       survivalActions, error) &&
              survivalActions.size() == 33,
              "parse all 33 ordered actions from the approved survival plan");

        bool survivalAssetsContained = true;
        for (const auto& action : survivalActions) {
            if (action.type != "ATTACH_LUA_SCRIPT" && action.type != "SET_MESH") continue;
            const fs::path relative(action.scriptPath);
            const fs::path candidate = (survivalAssets / relative).lexically_normal();
            const fs::path contained = candidate.lexically_relative(survivalAssets);
            survivalAssetsContained = survivalAssetsContained && !contained.empty() &&
                !contained.is_absolute() &&
                std::none_of(contained.begin(), contained.end(),
                    [](const fs::path& part) { return part == ".."; }) &&
                fs::is_regular_file(candidate);
        }
        check(survivalAssetsContained,
              "resolve every approved mesh and script to an existing file inside Assets");

        Scene approvedSurvivalScene;
        SceneSnapshot survivalSnapshot;
        EntityId lastSurvivalEntity = InvalidEntity;
        check(validateApprovedPlanTargets(approvedSurvivalScene, survivalActions, error) &&
              applyApprovedPlanActions(approvedSurvivalScene, survivalActions,
                                       survivalSnapshot, lastSurvivalEntity, error),
              "apply the approved survival plan through the production native executor");
        check(approvedSurvivalScene.entities().size() == 7,
              "native execution creates Player, enemy and five harvestable resources");

        const fs::path survivalScenePath = survivalScenes / "SurvivalDemo.aige";
        Scene survivalRuntimeScene;
        check(approvedSurvivalScene.saveToFile(survivalScenePath.string()) &&
              survivalRuntimeScene.loadFromFile(survivalScenePath.string()),
              "persist and reopen the scene produced by the approved survival plan");

        const auto findSurvivalEntity = [&](const std::string& wanted) {
            for (const EntityId id : survivalRuntimeScene.entities()) {
                const NameComponent* name = survivalRuntimeScene.name(id);
                if (name && name->value == wanted) return id;
            }
            return InvalidEntity;
        };
        const EntityId survivalPlayer = findSurvivalEntity("Player");
        const EntityId survivalEnemy = findSurvivalEntity("ForestEnemy");
        check(survivalPlayer != InvalidEntity && survivalEnemy != InvalidEntity &&
              survivalRuntimeScene.health(survivalPlayer) &&
              survivalRuntimeScene.health(survivalEnemy) &&
              survivalRuntimeScene.script(survivalPlayer) &&
              survivalRuntimeScene.script(survivalEnemy),
              "reopened plan retains health and attached gameplay scripts for both actors");

        PhysicsWorld survivalPhysics;
        const auto addApprovedBody = [&](EntityId id) {
            const PhysicsComponent* component = survivalRuntimeScene.physics(id);
            if (!component) return false;
            RigidBody body;
            body.mass = component->body.mass;
            body.restitution = component->body.restitution;
            body.velocity = component->body.velocity;
            body.useGravity = component->body.useGravity;
            body.isStatic = component->body.isStatic;
            return survivalPhysics.addBoxBody(
                id, BoxCollider{component->collider.halfExtents}, body);
        };
        check(addApprovedBody(survivalPlayer) && addApprovedBody(survivalEnemy),
              "create runtime physics bodies from the approved Player and enemy components");

        ScriptSystem approvedSurvivalScripts;
        check(approvedSurvivalScripts.start(survivalRuntimeScene,
                                            survivalAssets.string(), &survivalPhysics),
              "start all approved survival Lua scripts in one runtime session");
        int approvedHarvestCount = 0;
        for (int i = 0; i < 5; ++i) {
            EntityId harvested = InvalidEntity;
            if (approvedSurvivalScripts.interactNearest(
                    survivalRuntimeScene, survivalPlayer, &harvested) &&
                harvested != InvalidEntity)
                ++approvedHarvestCount;
        }
        const InventoryComponent* gathered = survivalRuntimeScene.inventory(survivalPlayer);
        const auto quantityOf = [&](const char* itemId) {
            if (!gathered) return std::uint32_t{0};
            const auto found = std::find_if(gathered->stacks.begin(), gathered->stacks.end(),
                [&](const InventoryStack& stack) { return stack.itemId == itemId; });
            return found == gathered->stacks.end() ? std::uint32_t{0} : found->quantity;
        };
        check(approvedHarvestCount == 5 && quantityOf("wood") == 3 &&
              quantityOf("stone") == 2,
              "approved resource entities transfer three wood and two stone into inventory");

        LuaRuntime approvedCrafter;
        check(approvedCrafter.initialize() &&
              approvedCrafter.bindEntity(survivalRuntimeScene, survivalPlayer) &&
              approvedCrafter.executeFile((survivalAssets / "player_survival.lua").string()) &&
              approvedCrafter.executeString(
                  "assert(crafting.craft({ingredients={{item_id='wood', quantity=3},"
                  "{item_id='stone', quantity=2}},result={item_id='wooden_axe', quantity=1}}));"
                  "assert(entity.get_item_count('wooden_axe') == 1)"),
              "craft a wooden axe from resources collected in the approved-plan runtime");

        approvedSurvivalScripts.setMouseButtonDown("Left", true);
        approvedSurvivalScripts.update(survivalRuntimeScene, 1.0f / 60.0f);
        check(survivalRuntimeScene.health(survivalEnemy) &&
              std::abs(survivalRuntimeScene.health(survivalEnemy)->current - 35.0f) < 0.001f &&
              survivalRuntimeScene.health(survivalPlayer) &&
              survivalRuntimeScene.health(survivalPlayer)->current < 100.0f,
              "approved Player and enemy scripts exchange damage during live runtime updates");
        approvedSurvivalScripts.setMouseButtonDown("Left", false);
        approvedSurvivalScripts.update(survivalRuntimeScene, 1.0f / 60.0f);
        approvedSurvivalScripts.setMouseButtonDown("Left", true);
        approvedSurvivalScripts.update(survivalRuntimeScene, 1.0f / 60.0f);
        approvedSurvivalScripts.setMouseButtonDown("Left", false);
        approvedSurvivalScripts.update(survivalRuntimeScene, 1.0f / 60.0f);
        approvedSurvivalScripts.setMouseButtonDown("Left", true);
        approvedSurvivalScripts.update(survivalRuntimeScene, 1.0f / 60.0f);
        check(survivalRuntimeScene.health(survivalEnemy) &&
              std::abs(survivalRuntimeScene.health(survivalEnemy)->current) < 0.001f,
              "approved survival runtime can defeat its generated enemy");

        const fs::path survivalProgressPath = survivalScenes / "SurvivalProgress.aige";
        Scene persistedSurvivalProgress;
        check(survivalRuntimeScene.saveToFile(survivalProgressPath.string()) &&
              persistedSurvivalProgress.loadFromFile(survivalProgressPath.string()),
              "save and reload the generated survival session after combat");
        const EntityId persistedPlayer = [&]() {
            for (const EntityId id : persistedSurvivalProgress.entities()) {
                const NameComponent* name = persistedSurvivalProgress.name(id);
                if (name && name->value == "Player") return id;
            }
            return InvalidEntity;
        }();
        const InventoryComponent* persistedGathered = persistedSurvivalProgress.inventory(persistedPlayer);
        check(persistedGathered && persistedGathered->stacks.size() == 1 &&
              persistedGathered->stacks[0].itemId == "wooden_axe" &&
              persistedGathered->stacks[0].quantity == 1,
              "approved survival save preserves the crafted axe after reload");
        approvedSurvivalScripts.stop();
        fs::remove_all(survivalRoot, survivalError);
    }

    fs::remove_all(projectRoot, filesystemError);
    if (failures != 0) {
        std::cerr << failures << " playable-project integration test(s) failed.\n";
        return 1;
    }
    std::cout << "All playable-project integration tests passed.\n";
    return 0;
}
