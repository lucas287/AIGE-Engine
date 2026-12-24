#include "aige/ai/ApprovedPlanReceipt.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
namespace {
int failures = 0;
void check(bool ok, const char* label) {
    if (ok) std::cout << "[PASS] " << label << '\\n';
    else { std::cerr << "[FAIL] " << label << '\\n'; ++failures; }
}
std::string read(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
}
int main() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "AIGE_ApprovedPlanReceiptTests";
    std::error_code ec; fs::remove_all(root, ec); fs::create_directories(root, ec);
    const fs::path receipt = root / "last_result.txt";
    const std::string taskId = "task-0123456789abcdef0123456789abcdef";
    { std::ofstream old(receipt); old << "old"; }
    std::string error;
    check(aige::writeApprovedPlanReceipt(receipt, taskId, 7, error),
          "publish valid receipt");
    check(read(receipt) == "AIGE_RESULT_V1\\n" + taskId + "\\napplied\\n7\\n",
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
    fs::remove_all(root, ec);
    return failures ? 1 : 0;
}
