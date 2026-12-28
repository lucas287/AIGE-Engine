#pragma once
#include "aige/ai/ApprovedPlanAction.hpp"
#include "aige/ai/ApprovedPlanBatch.hpp"
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>
namespace aige {
enum class ApprovedPlanPrepareStatus {
    NoWork, Ready, Recovered, RecoveryBlocked, InvalidPlan, ClaimFailed
};
struct ApprovedPlanPreparation {
    ApprovedPlanPrepareStatus status{ApprovedPlanPrepareStatus::NoWork};
    std::string taskId;
    std::string contentSha256;
    ApprovedPlanBatchIdentity batchIdentity;
    bool hasBatchIdentity{false};
    std::vector<ApprovedPlanAction> actions;
    std::filesystem::path processingPath;
    std::string claimedContents;
    std::string message;
};
ApprovedPlanPreparation prepareApprovedPlan(const std::filesystem::path& projectRoot);
bool quarantineApprovedPlanFile(const std::filesystem::path& processingPath,
                                const std::filesystem::path& approvedPath,
                                std::filesystem::path& rejectedPath,
                                std::string& error);
bool completeApprovedPlan(const ApprovedPlanPreparation& prepared,
                          const std::filesystem::path& projectRoot,
                          std::string& error);
} // namespace aige
