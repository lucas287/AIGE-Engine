#include "aige/ai/ApprovedPlanProtocol.hpp"

#include <algorithm>
#include <stdexcept>

namespace aige {

bool readApprovedPlanHeader(
    std::istream& input,
    std::string& taskId,
    std::size_t& actionCount,
    std::string& error
) {
    std::string header;
    std::string countLine;
    taskId.clear();
    actionCount = 0;
    error.clear();

    if (!std::getline(input, header) || header != "AIGE_APPROVED_PLAN_V1" ||
        !std::getline(input, taskId) || taskId.size() != 37 ||
        taskId.rfind("task-", 0) != 0 ||
        !std::all_of(taskId.begin() + 5, taskId.end(), [](unsigned char ch) {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        }) || !std::getline(input, countLine)) {
        error = "cabecalho ou identificador incorreto.";
        return false;
    }

    if (countLine.empty() ||
        !std::all_of(countLine.begin(), countLine.end(), [](unsigned char ch) {
            return ch >= '0' && ch <= '9';
        })) {
        error = "quantidade de acoes invalida.";
        return false;
    }

    try {
        std::size_t parsed = 0;
        const unsigned long count = std::stoul(countLine, &parsed);
        if (parsed != countLine.size() || count == 0 || count > 100) {
            error = "quantidade de acoes invalida.";
            return false;
        }
        actionCount = static_cast<std::size_t>(count);
    } catch (const std::exception&) {
        error = "quantidade de acoes invalida.";
        return false;
    }
    return true;
}

} // namespace aige
