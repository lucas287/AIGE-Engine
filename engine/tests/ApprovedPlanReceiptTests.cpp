#include "aige/ai/ApprovedPlanReceipt.hpp"
#include <filesystem>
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
    const fs::path root = fs::temp_directory_path() / "AIGE_ApprovedPlanReceiptTests";
    std::error_code ec; fs::remove_all(root, ec); fs::create_directories(root, ec);
    const fs::path receipt = root / "last_result.txt";
    { std::ofstream old(receipt); old << "old"; }
    std::string error;
    check(aige::writeApprovedPlanReceipt(receipt, "task-0123456789abcdef0123456789abcdef", 7, error),
          "publish valid receipt");
    check(read(receipt) == "AIGE_RESULT_V1\ntask-0123456789abcdef0123456789abcdef\napplied\n7\n",
          "write complete protocol document");
    check(!fs::exists(receipt.string() + ".tmp"), "remove temporary file after success");
    const auto previous = read(receipt);
    check(!aige::writeApprovedPlanReceipt(receipt, "", 7, error), "reject empty task id");
    check(read(receipt) == previous, "preserve prior receipt after invalid input");
    const fs::path blocked = root / "blocked"; fs::create_directory(blocked, ec);
    check(!aige::writeApprovedPlanReceipt(blocked, "task-valid", 2, error),
          "report destination publication failure");
    check(fs::is_directory(blocked), "preserve destination on publication failure");
    check(aige::approvedPlanReceiptMatches(receipt, "task-0123456789abcdef0123456789abcdef", 7),
          "recognize matching completed task receipt");
    check(!aige::approvedPlanReceiptMatches(receipt, "another-task", 7),
          "reject receipt belonging to another task");
    check(!aige::approvedPlanReceiptMatches(receipt, "task-0123456789abcdef0123456789abcdef", 8),
          "reject receipt with different action count");
    fs::remove_all(root, ec);
    return failures ? 1 : 0;
}
