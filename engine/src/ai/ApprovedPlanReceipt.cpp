#include "aige/ai/ApprovedPlanReceipt.hpp"
#include <fstream>
#include <sstream>
#include <iterator>
#include <windows.h>
namespace aige {
bool writeApprovedPlanReceipt(const std::filesystem::path& destination,
    const std::string& taskId, std::size_t actionCount, std::string& error) {
    error.clear();
    if (taskId.empty() || actionCount == 0 || destination.empty()) {
        error = "dados invalidos para confirmar a execucao do plano.";
        return false;
    }
    std::filesystem::path temporary = destination;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) { error = "nao foi possivel criar o recibo temporario."; return false; }
        output << "AIGE_RESULT_V1\n" << taskId << "\napplied\n" << actionCount << "\n";
        output.flush();
        if (!output) {
            output.close();
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            error = "nao foi possivel gravar o recibo completo.";
            return false;
        }
    }
    if (!MoveFileExW(temporary.c_str(), destination.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        error = "nao foi possivel publicar o recibo de execucao.";
        return false;
    }
    return true;
}

bool approvedPlanReceiptMatches(const std::filesystem::path& receipt,
    const std::string& taskId, std::size_t actionCount) {
    if (taskId.empty() || actionCount == 0 || receipt.empty()) return false;
    std::ifstream input(receipt, std::ios::binary);
    if (!input) return false;
    std::ostringstream expected;
    expected << "AIGE_RESULT_V1\\n" << taskId << "\\napplied\\n" << actionCount << "\\n";
    const std::string actual((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
    return input.eof() && actual == expected.str();
}
}
