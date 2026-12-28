#include "aige/ai/ApprovedPlanBatchJournal.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {
int failures = 0;
void check(bool value, const char* label) {
    if (value) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}
aige::ApprovedPlanBatchIdentity batch(std::size_t index) {
    return {"task-0123456789abcdef0123456789abcdef",
            "batch-abcdef0123456789abcdef0123456789", index, 2, 40};
}
}

int main() {
    const auto root = std::filesystem::temp_directory_path() / "aige_batch_journal_tests";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    const auto path = root / ".aige" / "ai" / "batch.journal";
    const std::string digestA(64, 'a');
    const std::string digestB(64, 'b');
    std::string error;
    aige::ApprovedPlanBatchJournal loaded;

    check(aige::beginApprovedPlanBatch(path, batch(1), digestA, error),
          "persist first batch as applying before scene mutation");
    check(aige::readApprovedPlanBatchJournal(path, loaded, error) &&
          loaded.state == aige::ApprovedPlanBatchJournalState::Applying &&
          aige::sameApprovedPlanBatch(loaded.identity, batch(1)) &&
          loaded.contentSha256 == digestA,
          "read back exact in-progress batch journal");
    check(!aige::beginApprovedPlanBatch(path, batch(2), digestB, error),
          "block next batch while previous batch is unresolved");
    check(!aige::completeApprovedPlanBatch(path, batch(1), digestB, error),
          "reject completion with a different content hash");
    check(aige::completeApprovedPlanBatch(path, batch(1), digestA, error),
          "mark exact in-progress batch completed");
    check(!aige::completeApprovedPlanBatch(path, batch(1), digestA, error),
          "reject duplicate completion");
    check(aige::beginApprovedPlanBatch(path, batch(2), digestB, error),
          "allow only the immediate next batch after durable completion");
    check(!aige::beginApprovedPlanBatch(path, batch(2), digestB, error),
          "block replay while second batch is unresolved");
    check(aige::completeApprovedPlanBatch(path, batch(2), digestB, error),
          "complete the final batch of the sequence");
    check(!aige::beginApprovedPlanBatch(path, batch(1), digestA, error),
          "reject reuse of a completed task and batch identity");
    const aige::ApprovedPlanBatchIdentity nextTask{
        "task-1123456789abcdef0123456789abcdef",
        "batch-bcdef0123456789abcdef0123456789a", 1, 1, 1};
    check(aige::beginApprovedPlanBatch(path, nextTask, digestA, error),
          "allow a fresh task after the previous sequence is fully completed");

    const auto corrupt = root / "corrupt.journal";
    { std::ofstream out(corrupt); out << "AIGE_BATCH_JOURNAL_V1\napplying\nmalformed\n"; }
    check(!aige::readApprovedPlanBatchJournal(corrupt, loaded, error),
          "reject truncated or malformed journal data");
    check(!aige::beginApprovedPlanBatch(root / "bad.journal", batch(1), "not-a-hash", error),
          "reject malformed SHA-256 fingerprints");
    std::filesystem::remove_all(root, ec);
    if (failures) return 1;
    std::cout << "All approved-plan batch journal tests passed.\n";
    return 0;
}
