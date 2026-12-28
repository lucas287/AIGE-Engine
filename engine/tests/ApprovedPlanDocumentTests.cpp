#include "aige/ai/ApprovedPlanDocument.hpp"
#include "aige/ai/ApprovedPlanExecutor.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool condition, const char* label) {
    if (condition) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}

std::string document(const std::string& count, const std::string& body) {
    return "AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n" +
           count + "\n" + body;
}
}

int main() {
    using namespace aige;
    {
        const std::string v2 =
            "AIGE_APPROVED_PLAN_V2\\n"
            "task-0123456789abcdef0123456789abcdef\\n"
            "batch-abcdef0123456789abcdef0123456789\\n"
            "2\\n3\\n1\\n"
            "CREATE_ENTITY\\tPlayer\\n";
        std::istringstream input(v2);
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        ApprovedPlanBatchIdentity batch;
        const bool parsed = readApprovedPlanDocument(input, taskId, actions, error, &batch);
        check(parsed && taskId == batch.taskId &&
              batch.batchId == "batch-abcdef0123456789abcdef0123456789" &&
              batch.batchIndex == 2 && batch.batchCount == 3 &&
              batch.actionCount == 1 && actions.size() == 1,
              "read V2 plan and preserve its exact approved batch identity");
    }
    {
        const std::string invalid =
            "AIGE_APPROVED_PLAN_V2\\n"
            "task-0123456789abcdef0123456789abcdef\\n"
            "batch-abcdef0123456789abcdef0123456789\\n"
            "3\\n2\\n1\\n"
            "CREATE_ENTITY\\tPlayer\\n";
        std::istringstream input(invalid);
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        ApprovedPlanBatchIdentity batch;
        check(!readApprovedPlanDocument(input, taskId, actions, error, &batch) &&
              actions.empty(),
              "reject a V2 batch index outside its declared sequence");
    }
    {
        const std::string malformed =
            "AIGE_APPROVED_PLAN_V2\\n"
            "task-0123456789abcdef0123456789abcdef\\n"
            "batch-invalid\\n"
            "1\\n2\\n1\\n"
            "CREATE_ENTITY\\tPlayer\\n";
        std::istringstream input(malformed);
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        ApprovedPlanBatchIdentity batch;
        check(!readApprovedPlanDocument(input, taskId, actions, error, &batch),
              "reject malformed V2 batch identifiers");
    }
    {
        std::istringstream input(document("3",
            "CREATE_SCENE\tDemo\n"
            "CREATE_ENTITY\tPlayer\n"
            "SET_TRANSFORM\tPlayer\t1\t2\t3\t\t\t\t1\t1\t1\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(readApprovedPlanDocument(input, taskId, actions, error),
              "read a complete multi-action document");
        check(taskId == "task-0123456789abcdef0123456789abcdef" &&
              actions.size() == 3 && actions[0].type == "CREATE_SCENE" &&
              actions[1].name == "Player" && actions[2].target == "Player",
              "return the task id and parsed action sequence");
    }
    {
        std::istringstream input(document("2", "CREATE_ENTITY\tPlayer\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(!readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.empty() && error.find("menor") != std::string::npos,
              "reject a truncated action list and clear partial output");
    }
    {
        std::istringstream input(document("1",
            "CREATE_ENTITY\tPlayer\nCREATE_ENTITY\tExtra\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(!readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.empty() && error.find("extra") != std::string::npos,
              "reject undeclared trailing actions");
    }
    {
        std::istringstream input(document("1", "UNKNOWN\tPlayer\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(!readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.empty() && error.find("acao 1") != std::string::npos,
              "reject an invalid action with its one-based index");
    }
    {
        std::istringstream input(document("2",
            "CREATE_SCENE\tDemo\nCREATE_SCENE\tOther\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(!readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.empty(),
              "reject CREATE_SCENE outside the first action");
    }
    {
        std::istringstream input(document("1", "CREATE_ENTITY\tPlayer\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.size() == 1,
              "accept a document ending with a single newline");
    }
    {
        std::ifstream fixture(std::filesystem::path(AIGE_REPO_ROOT) /
            "tests" / "fixtures" / "approved_plan_v1_contract.txt", std::ios::binary);
        std::string fixtureText{
            std::istreambuf_iterator<char>(fixture),
            std::istreambuf_iterator<char>()};
        const std::string placeholder = "{{TASK_ID}}";
        const auto marker = fixtureText.find(placeholder);
        if (marker != std::string::npos) {
            fixtureText.replace(marker, placeholder.size(),
                "task-0123456789abcdef0123456789abcdef");
        }
        std::istringstream input(fixtureText);
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(fixture.good() || fixture.eof(),
              "load the shared Python/C++ approved-plan contract fixture");
        const bool parsed = readApprovedPlanDocument(input, taskId, actions, error);
        check(parsed &&
              taskId == "task-0123456789abcdef0123456789abcdef" &&
              actions.size() == 9 && actions.front().type == "CREATE_SCENE" &&
              actions[1].type == "CREATE_ENTITY" &&
              actions[2].type == "CREATE_ENTITY" &&
              actions[3].type == "CREATE_ENTITY" &&
              actions[4].type == "SET_TRANSFORM" &&
              actions[5].type == "SET_PHYSICS" &&
              actions[6].type == "SET_CAMERA" &&
              actions[7].type == "SET_DIRECTIONAL_LIGHT" &&
              actions[8].type == "ATTACH_LUA_SCRIPT",
              "native C++ parser accepts the shared orchestrator handoff fixture");

        Scene generated;
        SceneSnapshot before;
        EntityId lastCreated = InvalidEntity;
        check(parsed && validateApprovedPlanTargets(generated, actions, error) &&
              applyApprovedPlanActions(generated, actions, before, lastCreated, error),
              "native editor executor applies the exact shared orchestrator fixture");
        EntityId player = InvalidEntity;
        EntityId camera = InvalidEntity;
        EntityId sun = InvalidEntity;
        for (const EntityId id : generated.entities()) {
            const auto* name = generated.name(id);
            if (!name) continue;
            if (name->value == "Player") player = id;
            else if (name->value == "Main Camera") camera = id;
            else if (name->value == "Sun") sun = id;
        }
        const auto* playerTransform = player != InvalidEntity ? generated.transform(player) : nullptr;
        const auto* playerPhysics = player != InvalidEntity ? generated.physics(player) : nullptr;
        const auto* playerScript = player != InvalidEntity ? generated.script(player) : nullptr;
        const auto* cameraComponent = camera != InvalidEntity ? generated.camera(camera) : nullptr;
        const auto* light = sun != InvalidEntity ? generated.directionalLight(sun) : nullptr;
        check(generated.entities().size() == 3 &&
              playerTransform && playerTransform->value.position.x == 1.0f &&
              playerTransform->value.position.y == 2.0f &&
              playerTransform->value.position.z == 3.0f &&
              playerPhysics && playerScript &&
              playerScript->assetPath == "Scripts/player.lua" &&
              cameraComponent && cameraComponent->primary && light,
              "native execution persists Player transform, physics, Lua, primary camera and light");

        namespace fs = std::filesystem;
        const fs::path roundTripRoot = fs::temp_directory_path() / "AIGE_ApprovedPlanDocumentTests";
        std::error_code cleanupError;
        fs::remove_all(roundTripRoot, cleanupError);
        cleanupError.clear();
        fs::create_directories(roundTripRoot, cleanupError);
        const fs::path sceneFile = roundTripRoot / "Generated.aige";
        const bool saved = !cleanupError && generated.saveToFile(sceneFile.string());
        Scene reopened;
        const bool loaded = saved && reopened.loadFromFile(sceneFile.string());
        check(saved && loaded,
              "save and reopen the scene produced by the shared approved-plan fixture");

        if (loaded) {
            EntityId reopenedPlayer = InvalidEntity;
            EntityId reopenedCamera = InvalidEntity;
            EntityId reopenedSun = InvalidEntity;
            for (const EntityId id : reopened.entities()) {
                const auto* name = reopened.name(id);
                if (!name) continue;
                if (name->value == "Player") reopenedPlayer = id;
                else if (name->value == "Main Camera") reopenedCamera = id;
                else if (name->value == "Sun") reopenedSun = id;
            }
            const auto* reopenedTransform = reopenedPlayer != InvalidEntity
                ? reopened.transform(reopenedPlayer) : nullptr;
            const auto* reopenedPhysics = reopenedPlayer != InvalidEntity
                ? reopened.physics(reopenedPlayer) : nullptr;
            const auto* reopenedScript = reopenedPlayer != InvalidEntity
                ? reopened.script(reopenedPlayer) : nullptr;
            const auto* reopenedCameraComponent = reopenedCamera != InvalidEntity
                ? reopened.camera(reopenedCamera) : nullptr;
            const auto* reopenedLight = reopenedSun != InvalidEntity
                ? reopened.directionalLight(reopenedSun) : nullptr;
            check(reopened.entities().size() == 3 &&
                  reopenedTransform && reopenedTransform->value.position.x == 1.0f &&
                  reopenedTransform->value.position.y == 2.0f &&
                  reopenedTransform->value.position.z == 3.0f &&
                  reopenedPhysics && reopenedScript &&
                  reopenedScript->assetPath == "Scripts/player.lua" &&
                  reopenedCameraComponent && reopenedCameraComponent->primary &&
                  reopenedLight,
                  "round-trip preserves Player, physics, Lua, primary camera and directional light");
        } else {
            check(false, "round-trip preserves generated gameplay components");
        }
        fs::remove_all(roundTripRoot, cleanupError);
    }
    if (failures) return 1;
    std::cout << "All approved-plan document tests passed.\n";
    return 0;
}
