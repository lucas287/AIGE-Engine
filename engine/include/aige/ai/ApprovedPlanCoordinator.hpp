#pragma once

#include "aige/ai/ApprovedPlanAction.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace aige {

enum class ApprovedPlanPrepareStatus {
    NoWork,
    Ready,
    Recovered,
    RecoveryBlocked,
    InvalidPlan,
    ClaimFailed
};

struct ApprovedPlanPreparation {
    ApprovedPlanPrepareStatus status{ApprovedPlanPrepareStatus::NoWork};
    std::string taskId;
    std::vector<ApprovedPlanAction> actions;
    std::filesystem::path processingPath;
    std::string claimedContents;
    std::string message;
};

// Owns the durable queue lifecycle up to a validated, claimed action batch.
// It never executes actions; the editor remains the only execution authority.
ApprovedPlanPreparation prepareApprovedPlan(const std::filesystem::path& projectRoot);

// Preserve rejected plans without overwriting earlier diagnostic files.
bool quarantineApprovedPlanFile(const std::filesystem::path& processingPath,
                                const std::filesystem::path& approvedPath,
                                std::filesystem::path& rejectedPath,
                                std::string& error);

// Publish success only after the caller has applied and persisted the scene.
bool completeApprovedPlan(const ApprovedPlanPreparation& prepared,
                          const std::filesystem::path& projectRoot,
                          std::string& error);

} // namespace aige
