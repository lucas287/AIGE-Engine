#include "aige/ai/ApprovedPlanBatch.hpp"

#include <iostream>
#include <string>

namespace {
int failures = 0;
void check(bool value, const char* label) {
    if (value) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}
aige::ApprovedPlanBatchIdentity batch(std::size_t index, std::size_t count = 3) {
    return {"task-0123456789abcdef0123456789abcdef",
            "batch-abcdef0123456789abcdef0123456789", index, count, 40};
}
}

int main() {
    std::string error;
    const auto first = batch(1);
    const auto second = batch(2);
    const auto third = batch(3);

    check(aige::validApprovedPlanBatchIdentity(first, error),
          "accept a valid bounded batch identity");
    check(aige::isFirstApprovedPlanBatch(first, error),
          "allow a new task to start at batch one");
    check(!aige::isFirstApprovedPlanBatch(second, error),
          "reject a task that attempts to skip its first batch");
    check(aige::isNextApprovedPlanBatch(second, first, error),
          "allow only the immediate next batch");
    check(aige::isNextApprovedPlanBatch(third, second, error),
          "advance a sequence one batch at a time");
    check(!aige::isNextApprovedPlanBatch(third, first, error),
          "reject skipped batches");
    check(!aige::isNextApprovedPlanBatch(first, first, error),
          "reject replay of an already completed batch");
    check(!aige::isNextApprovedPlanBatch(
              batch(2, 4), first, error),
          "reject a changed total batch count");
    auto otherTask = second;
    otherTask.taskId = "task-abcdef0123456789abcdef0123456789";
    check(!aige::isNextApprovedPlanBatch(otherTask, first, error),
          "reject a batch from another task");
    auto otherSequence = second;
    otherSequence.batchId = "batch-0123456789abcdef0123456789abcdef";
    check(!aige::isNextApprovedPlanBatch(otherSequence, first, error),
          "reject a batch from another sequence");
    auto tooManyActions = first;
    tooManyActions.actionCount = 101;
    check(!aige::validApprovedPlanBatchIdentity(tooManyActions, error),
          "keep the editor action limit enforced per batch");
    auto tooManyBatches = first;
    tooManyBatches.batchCount = 1001;
    check(!aige::validApprovedPlanBatchIdentity(tooManyBatches, error),
          "bound the total number of batches");
    auto malformed = first;
    malformed.batchId.back() = 'G';
    check(!aige::validApprovedPlanBatchIdentity(malformed, error),
          "reject malformed batch identifiers");
    check(aige::sameApprovedPlanBatch(second, second),
          "recognize an exact batch identity");
    check(!aige::sameApprovedPlanBatch(first, second),
          "distinguish different batch indices");

    if (failures) return 1;
    std::cout << "All approved-plan batch sequencing tests passed.\n";
    return 0;
}
