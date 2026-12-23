#include "aige/ai/ApprovedPlanDocument.hpp"

#include "aige/ai/ApprovedPlanFields.hpp"
#include "aige/ai/ApprovedPlanProtocol.hpp"

#include <cstddef>
#include <string>

namespace aige {

bool readApprovedPlanDocument(
    std::istream& input,
    std::string& taskId,
    std::vector<ApprovedPlanAction>& actions,
    std::string& error
) {
    taskId.clear();
    actions.clear();
    error.clear();

    std::size_t actionCount = 0;
    if (!readApprovedPlanHeader(input, taskId, actionCount, error)) return false;

    actions.reserve(actionCount);
    std::string line;
    for (std::size_t index = 0; index < actionCount; ++index) {
        if (!std::getline(input, line)) {
            error = "quantidade de acoes menor que a declarada.";
            actions.clear();
            return false;
        }
        // Match the header parser: tolerate Windows CRLF and Unix LF files.
        if (!line.empty() && line.back() == '\r') line.pop_back();

        ApprovedPlanAction action;
        std::string actionError;
        if (!parseApprovedPlanAction(
                splitApprovedPlanFields(line), index == 0, action, actionError)) {
            error = "acao " + std::to_string(index + 1) + ": " + actionError;
            actions.clear();
            return false;
        }
        actions.push_back(std::move(action));
    }

    if (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) {
            error = "conteudo extra apos a ultima acao.";
            actions.clear();
            return false;
        }
        // A single terminal newline (including CRLF) is valid, but any
        // subsequent non-empty line remains rejected.
        while (std::getline(input, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) {
                error = "conteudo extra apos a ultima acao.";
                actions.clear();
                return false;
            }
        }
    }
    if (input.bad()) {
        error = "falha ao ler o documento do plano.";
        actions.clear();
        return false;
    }

    return true;
}

} // namespace aige
