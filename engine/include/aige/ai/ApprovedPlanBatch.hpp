#pragma once

#include <cstddef>
#include <string>

namespace aige {

// Identity carried by every independently approved editor batch.
// Batch indices are one-based; actionCount remains bounded by the V1 editor limit.
struct ApprovedPlanBatchIdentity {
    std::string taskId;
    std::string batchId;
    std::size_t batchIndex{0};
    std::size_t batchCount{0};
    std::size_t actionCount{0};
};

bool validApprovedPlanBatchIdentity(
    const ApprovedPlanBatchIdentity& identity,
    std::string& error
);

// A task may start only at batch 1. Later batches must immediately follow
// the last durably completed batch and retain the same task/batch identity.
bool isFirstApprovedPlanBatch(
    const ApprovedPlanBatchIdentity& candidate,
    std::string& error
);

bool isNextApprovedPlanBatch(
    const ApprovedPlanBatchIdentity& candidate,
    const ApprovedPlanBatchIdentity& completed,
    std::string& error
);

bool sameApprovedPlanBatch(
    const ApprovedPlanBatchIdentity& left,
    const ApprovedPlanBatchIdentity& right
);

} // namespace aige
