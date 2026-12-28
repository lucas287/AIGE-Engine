#pragma once
#include <cstddef>
#include <filesystem>
#include <string>
namespace aige {
bool approvedPlanSha256(const std::string& contents, std::string& digest, std::string& error);
bool writeApprovedPlanReceipt(const std::filesystem::path& destination,
    const std::string& taskId, std::size_t actionCount, std::string& error);
bool writeApprovedPlanReceipt(const std::filesystem::path& destination,
    const std::string& taskId, std::size_t actionCount,
    const std::string& sha256, std::string& error);
enum class ApprovedPlanClaimResult {
    NoApprovedPlan,
    Claimed,
    ProcessingAlreadyExists,
    InvalidApprovedPlan,
    ClaimFailed
};
ApprovedPlanClaimResult claimApprovedPlanFile(
    const std::filesystem::path& approvedPlan,
    const std::filesystem::path& processingPlan,
    std::string& contents,
    std::string& error);
enum class ApprovedPlanRecoveryResult {
    NoProcessingPlan,
    Recovered,
    InvalidProcessingPlan,
    ReceiptMismatch,
    CleanupFailed
};
ApprovedPlanRecoveryResult recoverApprovedPlanProcessingFile(
    const std::filesystem::path& processingPlan,
    const std::filesystem::path& receipt,
    std::string& error);
bool approvedPlanReceiptMatches(const std::filesystem::path& receipt,
    const std::string& taskId, std::size_t actionCount);
bool approvedPlanReceiptMatches(const std::filesystem::path& receipt,
    const std::string& taskId, std::size_t actionCount,
    const std::string& sha256);
}
