#include "aige/ai/ApprovedPlanReceipt.hpp"
#include "aige/ai/ApprovedPlanCoordinator.hpp"
#include "aige/ai/ApprovedPlanExecutor.hpp"
#include "aige/scene/Scene.hpp"
#include <filesystem>
#include <atomic>
#include <thread>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
namespace {
int failures = 0;
void check(bool ok, const char* label) {
    if (ok) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}
std::string read(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
}
int main() {
    namespace fs = std::filesystem;
    const fs::path fixturePath = fs::path(AIGE_REPO_ROOT) /
        "engine" / "tests" / "fixtures" / "ai_playable_vertical_slice_v1.txt";
    std::ifstream fixtureInput(fixturePath, std::ios::binary);
    std::string fixture((std::istreambuf_iterator<char>(fixtureInput)),
                        std::istreambuf_iterator<char>());
    const std::string taskId = "task-0123456789abcdef0123456789abcdef";
    const std::string token = "{{TASK_ID}}";
    const auto tokenPosition = fixture.find(token);
    if (tokenPosition != std::string::npos) fixture.replace(tokenPosition, token.size(), taskId);
    const fs::path root = fs::temp_directory_path() / "AIGE_ApprovedPlanReceiptTests";
    std::error_code ec; fs::remove_all(root, ec); fs::create_directories(root, ec);
    const fs::path receipt = root / "last_result.txt";
    { std::ofstream old(receipt); old << "old"; }
    std::string error;
    check(aige::writeApprovedPlanReceipt(receipt, taskId, 7, error),
          "publish valid receipt");
    check(read(receipt) == "AIGE_RESULT_V1\n" + taskId + "\napplied\n7\n",
          "write complete protocol document");
    check(!fs::exists(receipt.string() + ".tmp"), "remove temporary file after success");
    const auto previous = read(receipt);
    check(!aige::writeApprovedPlanReceipt(receipt, "", 7, error), "reject empty task id");
    check(!aige::writeApprovedPlanReceipt(receipt, "task-short", 7, error), "reject malformed task id");
    check(!aige::writeApprovedPlanReceipt(receipt, "task-0123456789ABCDEF0123456789abcdef", 7, error),
          "reject uppercase task id");
    check(!aige::writeApprovedPlanReceipt(receipt, taskId, 0, error), "reject zero action count");
    check(!aige::writeApprovedPlanReceipt(receipt, taskId, 101, error), "reject more than 100 actions");
    check(read(receipt) == previous, "preserve prior receipt after invalid input");
    const fs::path blocked = root / "blocked"; fs::create_directory(blocked, ec);
    check(!aige::writeApprovedPlanReceipt(blocked, taskId, 2, error),
          "report destination publication failure");
    check(fs::is_directory(blocked), "preserve destination on publication failure");
    check(aige::approvedPlanReceiptMatches(receipt, taskId, 7),
          "recognize matching completed task receipt");
    check(!aige::approvedPlanReceiptMatches(receipt, "another-task", 7),
          "reject receipt belonging to another task");
    check(!aige::approvedPlanReceiptMatches(receipt, taskId, 8),
          "reject receipt with different action count");
    check(!aige::approvedPlanReceiptMatches(receipt, taskId, 101),
          "reject matching requests outside the protocol action limit");

    const fs::path approved = root / "approved.plan";
    const fs::path claimed = root / "approved.plan.processing";
    std::string claimedContents;
    { std::ofstream plan(approved, std::ios::binary); plan << fixture; }
    check(aige::claimApprovedPlanFile(approved, claimed, claimedContents, error) ==
              aige::ApprovedPlanClaimResult::Claimed,
          "atomically claim approved plan for editor processing");
    check(claimedContents == fixture, "read exact bytes from the atomically claimed processing file");
    check(!fs::exists(approved) && fs::is_regular_file(claimed),
          "move approved plan into processing state exactly once");
    { std::ofstream plan(approved, std::ios::binary); plan << fixture; }
    check(aige::claimApprovedPlanFile(approved, claimed, claimedContents, error) ==
              aige::ApprovedPlanClaimResult::ProcessingAlreadyExists,
          "never overwrite an existing processing marker");
    check(fs::is_regular_file(claimed), "preserve existing processing marker");
    fs::remove(claimed, ec);
    fs::remove(approved, ec);
    { std::ofstream plan(approved, std::ios::binary); }
    check(aige::claimApprovedPlanFile(approved, claimed, claimedContents, error) ==
              aige::ApprovedPlanClaimResult::InvalidApprovedPlan,
          "reject empty approved plan before claiming");
    check(!fs::exists(approved) && fs::is_regular_file(claimed),
          "keep invalid claimed file in processing slot for rejection handling");
    fs::remove(claimed, ec);
    { std::ofstream plan(approved, std::ios::binary); plan << std::string(32 * 1024 + 1, 'x'); }
    check(aige::claimApprovedPlanFile(approved, claimed, claimedContents, error) ==
              aige::ApprovedPlanClaimResult::InvalidApprovedPlan,
          "reject oversized approved plan before claiming");
    check(!fs::exists(approved) && fs::is_regular_file(claimed),
          "keep oversized claimed file in processing slot for rejection handling");
    fs::remove(claimed, ec);

    // Two editor claim attempts racing for the same approved file must never
    // both receive the same plan as executable work.
    const fs::path raceApproved = root / "race-approved.plan";
    const fs::path raceProcessing = root / "race-approved.plan.processing";
    { std::ofstream plan(raceApproved, std::ios::binary); plan << fixture; }
    std::atomic<int> ready{0};
    std::atomic<bool> start{false};
    aige::ApprovedPlanClaimResult raceResults[2] = {
        aige::ApprovedPlanClaimResult::ClaimFailed,
        aige::ApprovedPlanClaimResult::ClaimFailed
    };
    std::string raceContents[2];
    std::string raceErrors[2];
    auto attemptClaim = [&](int index) {
        ready.fetch_add(1);
        while (!start.load()) std::this_thread::yield();
        raceResults[index] = aige::claimApprovedPlanFile(
            raceApproved, raceProcessing, raceContents[index], raceErrors[index]);
    };
    std::thread firstClaim(attemptClaim, 0);
    std::thread secondClaim(attemptClaim, 1);
    while (ready.load() != 2) std::this_thread::yield();
    start.store(true);
    firstClaim.join();
    secondClaim.join();
    const int successfulClaims =
        (raceResults[0] == aige::ApprovedPlanClaimResult::Claimed ? 1 : 0) +
        (raceResults[1] == aige::ApprovedPlanClaimResult::Claimed ? 1 : 0);

    check(successfulClaims == 1, "allow exactly one winner for concurrent plan claims");
    check(!fs::exists(raceApproved) && fs::is_regular_file(raceProcessing),
          "preserve one processing file after concurrent claims");
    check(read(raceProcessing) == fixture, "concurrent claim winner owns the exact approved bytes");
    fs::remove(raceProcessing, ec);

    const fs::path processing = root / "approved.plan.processing";
    const fs::path matchingReceipt = root / "matching_result.txt";
    check(aige::recoverApprovedPlanProcessingFile(processing, matchingReceipt, error) ==
              aige::ApprovedPlanRecoveryResult::NoProcessingPlan,
          "report absent processing plan without changing receipt");
    { std::ofstream plan(processing, std::ios::binary); plan << fixture; }
    check(aige::writeApprovedPlanReceipt(matchingReceipt, taskId, 18, error),
          "prepare receipt for interrupted 18-action plan");
    check(aige::recoverApprovedPlanProcessingFile(processing, matchingReceipt, error) ==
              aige::ApprovedPlanRecoveryResult::Recovered,
          "recover completed processing plan only when exact receipt matches");
    check(!fs::exists(processing), "remove processing marker after exact receipt recovery");


    { std::ofstream plan(processing, std::ios::binary); plan << fixture; }
    check(aige::recoverApprovedPlanProcessingFile(processing, receipt, error) ==
              aige::ApprovedPlanRecoveryResult::ReceiptMismatch,
          "preserve processing plan when receipt belongs to another task or count");
    check(fs::is_regular_file(processing), "do not delete processing plan without matching receipt");

    { std::ofstream plan(processing, std::ios::binary | std::ios::trunc); plan << "invalid"; }
    check(aige::recoverApprovedPlanProcessingFile(processing, matchingReceipt, error) ==
              aige::ApprovedPlanRecoveryResult::InvalidProcessingPlan,
          "preserve malformed interrupted plan");
    check(fs::is_regular_file(processing), "keep malformed processing plan for diagnosis");

    // Exercise the same queue coordinator used by Editor::processApprovedAiPlan.
    const fs::path coordinatedProject = root / "coordinated_project";
    const fs::path coordinatedAi = coordinatedProject / ".aige" / "ai";
    fs::create_directories(coordinatedAi, ec);
    const fs::path coordinatedApproved = coordinatedAi / "approved.plan";
    { std::ofstream plan(coordinatedApproved, std::ios::binary); plan << fixture; }
    const auto prepared = aige::prepareApprovedPlan(coordinatedProject);
    check(prepared.status == aige::ApprovedPlanPrepareStatus::Ready,
          "coordinator claims and parses an approved plan for editor execution");
    check(prepared.taskId == taskId && prepared.actions.size() == 18 &&
          fs::is_regular_file(prepared.processingPath) && !fs::exists(coordinatedApproved),
          "coordinator preserves task identity, ordered actions and processing state");
    const bool completed = aige::completeApprovedPlan(prepared, coordinatedProject, error);
    check(completed,
          "coordinator publishes success receipt and completes queue lifecycle");
    check(!fs::exists(prepared.processingPath) &&
          aige::approvedPlanReceiptMatches(coordinatedAi / "last_result.txt", taskId, 18, prepared.contentSha256),
          "coordinator removes processing marker only after matching durable receipt");

    const fs::path wrongRoot = root / "wrong_project_root";
    fs::create_directories(wrongRoot, ec);
    const fs::path boundaryProject = root / "boundary_project";
    const fs::path boundaryAi = boundaryProject / ".aige" / "ai";
    fs::create_directories(boundaryAi, ec);
    { std::ofstream plan(boundaryAi / "approved.plan", std::ios::binary); plan << fixture; }
    const auto boundaryPrepared = aige::prepareApprovedPlan(boundaryProject);
    check(boundaryPrepared.status == aige::ApprovedPlanPrepareStatus::Ready,
          "prepare plan for project-bound completion check");
    check(!aige::completeApprovedPlan(boundaryPrepared, wrongRoot, error) &&
          fs::is_regular_file(boundaryPrepared.processingPath) &&
          !fs::exists(boundaryAi / "last_result.txt"),
          "refuse to finalize a claimed plan against a different project root");
    check(aige::completeApprovedPlan(boundaryPrepared, boundaryProject, error),
          "allow finalization against the original project after rejected cross-project attempt");

    const fs::path tamperedProject = root / "tampered_project";
    const fs::path tamperedAi = tamperedProject / ".aige" / "ai";
    fs::create_directories(tamperedAi, ec);
    { std::ofstream plan(tamperedAi / "approved.plan", std::ios::binary); plan << fixture; }
    const auto tamperedPrepared = aige::prepareApprovedPlan(tamperedProject);
    std::string tamperedFixture = fixture;
    const std::string otherTaskId = "task-abcdef0123456789abcdef0123456789";
    const auto taskPosition = tamperedFixture.find(taskId);
    if (taskPosition != std::string::npos)
        tamperedFixture.replace(taskPosition, taskId.size(), otherTaskId);
    { std::ofstream plan(tamperedPrepared.processingPath, std::ios::binary | std::ios::trunc);
      plan << tamperedFixture; }
    check(!aige::completeApprovedPlan(tamperedPrepared, tamperedProject, error) &&
          !fs::exists(tamperedAi / "last_result.txt") &&
          fs::is_regular_file(tamperedPrepared.processingPath),
          "refuse success receipt when the claimed plan changes before finalization");

    const fs::path changedActionProject = root / "changed_action_project";
    const fs::path changedActionAi = changedActionProject / ".aige" / "ai";
    fs::create_directories(changedActionAi, ec);
    { std::ofstream plan(changedActionAi / "approved.plan", std::ios::binary); plan << fixture; }
    const auto changedActionPrepared = aige::prepareApprovedPlan(changedActionProject);
    std::string changedActionFixture = fixture;
    const auto sceneNamePosition = changedActionFixture.find("PlayableDemo");
    if (sceneNamePosition != std::string::npos)
        changedActionFixture.replace(sceneNamePosition, std::string("PlayableDemo").size(), "PlayableDeme");
    { std::ofstream plan(changedActionPrepared.processingPath, std::ios::binary | std::ios::trunc);
      plan << changedActionFixture; }
    check(!aige::completeApprovedPlan(changedActionPrepared, changedActionProject, error) &&
          !fs::exists(changedActionAi / "last_result.txt") &&
          fs::is_regular_file(changedActionPrepared.processingPath),
          "reject same-task same-action-count plan tampering before receipt publication");

    const fs::path recoveryProject = root / "recovery_project";
    const fs::path recoveryAi = recoveryProject / ".aige" / "ai";
    fs::create_directories(recoveryAi, ec);
    const fs::path recoveryProcessing = recoveryAi / "approved.plan.processing";
    { std::ofstream plan(recoveryProcessing, std::ios::binary); plan << fixture; }
    check(aige::writeApprovedPlanReceipt(recoveryAi / "last_result.txt", taskId, 18, error),
          "prepare a matching receipt for coordinator recovery");
    const auto recovered = aige::prepareApprovedPlan(recoveryProject);
    check(recovered.status == aige::ApprovedPlanPrepareStatus::Recovered &&
          !fs::exists(recoveryProcessing),
          "coordinator recovers a completed interrupted task without replaying it");

    const fs::path invalidProject = root / "invalid_project";
    const fs::path invalidAi = invalidProject / ".aige" / "ai";
    fs::create_directories(invalidAi, ec);
    const fs::path previousRejected = invalidAi / "approved.plan.rejected";
    { std::ofstream previous(previousRejected, std::ios::binary); previous << "previous rejection"; }
    { std::ofstream plan(invalidAi / "approved.plan", std::ios::binary); plan << "invalid"; }
    const auto invalid = aige::prepareApprovedPlan(invalidProject);
    check(invalid.status == aige::ApprovedPlanPrepareStatus::InvalidPlan &&
          fs::is_regular_file(previousRejected) &&
          read(previousRejected) == "previous rejection" &&
          fs::is_regular_file(invalidAi / "approved.plan.rejected.1") &&
          read(invalidAi / "approved.plan.rejected.1") == "invalid" &&
          !fs::exists(invalidAi / "approved.plan.processing"),
          "coordinator quarantines malformed plans without overwriting earlier rejection evidence");

    const auto noWork = aige::prepareApprovedPlan(root / "empty_project");
    check(noWork.status == aige::ApprovedPlanPrepareStatus::NoWork,
          "coordinator treats an empty queue as no work");

    // A late native execution failure must roll back all earlier mutations.
    // The claimed plan must not receive a success receipt, and startup recovery
    // must not replay it automatically.
    const fs::path failedExecutionProject = root / "failed_execution_project";
    const fs::path failedExecutionAi = failedExecutionProject / ".aige" / "ai";
    fs::create_directories(failedExecutionAi, ec);
    { std::ofstream plan(failedExecutionAi / "approved.plan", std::ios::binary); plan << fixture; }
    const auto failedExecutionPrepared = aige::prepareApprovedPlan(failedExecutionProject);
    aige::Scene rollbackScene;
    const aige::EntityId preservedEntity = rollbackScene.createEntity("PreservedEntity");
    if (auto* transform = rollbackScene.transform(preservedEntity))
        transform->value.position = glm::vec3(3.0f, 4.0f, 5.0f);
    const std::size_t originalEntityCount = rollbackScene.entities().size();
    std::vector<aige::ApprovedPlanAction> failingActions(2);
    failingActions[0].type = "CREATE_ENTITY";
    failingActions[0].name = "TransientEntity";
    failingActions[1].type = "CREATE_TERRAIN";
    failingActions[1].name = "InvalidTerrain";
    failingActions[1].terrainWidth = 1; // Heightfields require at least two samples per axis.
    failingActions[1].terrainDepth = 2;
    aige::SceneSnapshot rollbackSnapshot;
    aige::EntityId rollbackLastCreated = aige::InvalidEntity;
    const bool failedAsExpected = failedExecutionPrepared.status ==
            aige::ApprovedPlanPrepareStatus::Ready &&
        !aige::applyApprovedPlanActions(rollbackScene, failingActions,
                                        rollbackSnapshot, rollbackLastCreated, error);
    bool transientEntityExists = false;
    bool invalidTerrainExists = false;
    for (const aige::EntityId id : rollbackScene.entities()) {
        const auto* name = rollbackScene.name(id);
        if (!name) continue;
        transientEntityExists = transientEntityExists || name->value == "TransientEntity";
        invalidTerrainExists = invalidTerrainExists || name->value == "InvalidTerrain";
    }
    const auto* preservedTransform = rollbackScene.transform(preservedEntity);
    check(failedAsExpected && rollbackScene.entities().size() == originalEntityCount &&
          !transientEntityExists && !invalidTerrainExists && preservedTransform &&
          preservedTransform->value.position == glm::vec3(3.0f, 4.0f, 5.0f),
          "late terrain-generation failure restores the complete pre-execution scene snapshot");
    check(fs::is_regular_file(failedExecutionPrepared.processingPath) &&
          !fs::exists(failedExecutionAi / "last_result.txt"),
          "failed native execution leaves the claimed plan without a success receipt");
    const auto blockedAfterFailure = aige::prepareApprovedPlan(failedExecutionProject);
    check(blockedAfterFailure.status == aige::ApprovedPlanPrepareStatus::RecoveryBlocked &&
          fs::is_regular_file(failedExecutionPrepared.processingPath),
          "restart blocks automatic replay after an execution failure without a receipt");

    fs::remove_all(root, ec);
    return failures ? 1 : 0;
}
