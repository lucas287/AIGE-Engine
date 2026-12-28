#include "aige/ai/ApprovedPlanReceipt.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {
int failures = 0;
void check(bool condition, const char* label) {
    if (condition) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}
std::string read(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
void write(const std::filesystem::path& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
}
}

int main() {
    namespace fs = std::filesystem;
    std::string digest, error;
    check(aige::approvedPlanSha256("abc", digest, error) &&
          digest == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "calculate standard SHA-256 digest");

    const std::string taskId = "task-0123456789abcdef0123456789abcdef";
    const fs::path root = fs::temp_directory_path() / "AIGE_ApprovedPlanReceiptIntegrityTests";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    const fs::path receipt = root / "last_result.txt";
    check(aige::writeApprovedPlanReceipt(receipt, taskId, 3, digest, error),
          "write V2 receipt with SHA-256");
    check(read(receipt) == "AIGE_RESULT_V2\n" + taskId + "\napplied\n3\n" + digest + "\n",
          "persist digest in V2 receipt");
    check(aige::approvedPlanReceiptMatches(receipt, taskId, 3, digest),
          "match receipt with exact content digest");
    check(!aige::approvedPlanReceiptMatches(receipt, taskId, 3, std::string(64, '0')),
          "reject receipt with a different content digest");
    check(!aige::writeApprovedPlanReceipt(receipt, taskId, 3, "bad-hash", error),
          "reject malformed SHA-256 digest");
    check(aige::approvedPlanReceiptMatches(receipt, taskId, 3, digest),
          "preserve previous receipt after invalid digest");

    const fs::path fixturePath = fs::path(AIGE_REPO_ROOT) /
        "engine" / "tests" / "fixtures" / "ai_playable_vertical_slice_v1.txt";
    std::ifstream fixtureInput(fixturePath, std::ios::binary);
    std::string fixture((std::istreambuf_iterator<char>(fixtureInput)),
                        std::istreambuf_iterator<char>());
    const std::string placeholder = "{{TASK_ID}}";
    const auto placeholderAt = fixture.find(placeholder);
    if (placeholderAt != std::string::npos)
        fixture.replace(placeholderAt, placeholder.size(), taskId);
    check(!fixture.empty() && fixture.find(taskId) != std::string::npos,
          "load approved-plan recovery fixture");

    const fs::path processing = root / "approved.plan.processing";
    std::string planDigest;
    check(aige::approvedPlanSha256(fixture, planDigest, error),
          "hash complete approved-plan bytes");
    write(processing, fixture);
    check(aige::writeApprovedPlanReceipt(receipt, taskId, 18, planDigest, error),
          "write receipt for interrupted plan");
    std::string tampered = fixture;
    const auto nameAt = tampered.find("PlayableDemo");
    if (nameAt != std::string::npos)
        tampered.replace(nameAt, std::string("PlayableDemo").size(), "PlayableDeme");
    write(processing, tampered);
    check(aige::recoverApprovedPlanProcessingFile(processing, receipt, error) ==
              aige::ApprovedPlanRecoveryResult::ReceiptMismatch &&
          fs::is_regular_file(processing),
          "block recovery when same task and action count have altered plan bytes");

    write(processing, fixture);
    check(aige::recoverApprovedPlanProcessingFile(processing, receipt, error) ==
              aige::ApprovedPlanRecoveryResult::Recovered &&
          !fs::exists(processing),
          "recover exact plan when V2 receipt digest matches");

    write(processing, fixture);
    check(aige::writeApprovedPlanReceipt(receipt, taskId, 18, error),
          "write legacy V1 receipt");
    check(aige::recoverApprovedPlanProcessingFile(processing, receipt, error) ==
              aige::ApprovedPlanRecoveryResult::Recovered,
          "retain recovery compatibility with existing V1 receipts");

    fs::remove_all(root, ec);
    return failures == 0 ? 0 : 1;
}
