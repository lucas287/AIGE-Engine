#pragma once

#include "aige/ai/ApprovedPlanBatch.hpp"

#include <filesystem>
#include <string>

namespace aige {

enum class ApprovedPlanBatchJournalState { Applying, Completed };

struct ApprovedPlanBatchJournal {
    ApprovedPlanBatchIdentity identity;
    std::string contentSha256;
    ApprovedPlanBatchJournalState state{ApprovedPlanBatchJournalState::Applying};
};

bool readApprovedPlanBatchJournal(
    const std::filesystem::path& path,
    ApprovedPlanBatchJournal& journal,
    std::string& error);

bool beginApprovedPlanBatch(
    const std::filesystem::path& path,
    const ApprovedPlanBatchIdentity& identity,
    const std::string& contentSha256,
    std::string& error);

bool completeApprovedPlanBatch(
    const std::filesystem::path& path,
    const ApprovedPlanBatchIdentity& identity,
    const std::string& contentSha256,
    std::string& error);

} // namespace aige
