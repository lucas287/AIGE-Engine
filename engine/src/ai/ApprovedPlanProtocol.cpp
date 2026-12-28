#include "aige/ai/ApprovedPlanProtocol.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace aige {
namespace {
void removeCarriageReturn(std::string& line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
}
}

bool readApprovedPlanHeader(
    std::istream& input,
    std::string& taskId,
    std::size_t& actionCount,
    std::string& error,
    ApprovedPlanBatchIdentity* batchIdentity
) {
    std::string header;
    std::string countLine;
    taskId.clear();
    actionCount = 0;
    error.clear();
    if (batchIdentity) *batchIdentity = {};

    if (!std::getline(input, header) || !std::getline(input, taskId)) {
        error = "cabecalho ou identificador incorreto.";
        return false;
    }
    removeCarriageReturn(header);
    removeCarriageReturn(taskId);

    if ((header != "AIGE_APPROVED_PLAN_V1" &&
         header != "AIGE_APPROVED_PLAN_V2") ||
        taskId.size() != 37 || taskId.rfind("task-", 0) != 0 ||
        !std::all_of(taskId.begin() + 5, taskId.end(), [](unsigned char ch) {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        })) {
        error = "cabecalho ou identificador incorreto.";
        return false;
    }

    ApprovedPlanBatchIdentity parsedBatch;
    if (header == "AIGE_APPROVED_PLAN_V2") {
        std::string batchIndexLine;
        std::string batchCountLine;
        if (!std::getline(input, parsedBatch.batchId) ||
            !std::getline(input, batchIndexLine) ||
            !std::getline(input, batchCountLine) ||
            !std::getline(input, countLine)) {
            error = "metadados do lote incompletos.";
            return false;
        }
        removeCarriageReturn(parsedBatch.batchId);
        removeCarriageReturn(batchIndexLine);
        removeCarriageReturn(batchCountLine);
        parsedBatch.taskId = taskId;
        const auto parsePositive = [](const std::string& value, std::size_t& out) {
            if (value.empty() || !std::all_of(value.begin(), value.end(),
                [](unsigned char ch) { return ch >= '0' && ch <= '9'; })) return false;
            try {
                std::size_t consumed = 0;
                const auto parsed = std::stoull(value, &consumed);
                if (consumed != value.size() || parsed == 0 ||
                    parsed > static_cast<unsigned long long>(SIZE_MAX)) return false;
                out = static_cast<std::size_t>(parsed);
                return true;
            } catch (const std::exception&) { return false; }
        };
        if (!parsePositive(batchIndexLine, parsedBatch.batchIndex) ||
            !parsePositive(batchCountLine, parsedBatch.batchCount)) {
            error = "indice ou total de lotes invalido.";
            return false;
        }
    } else if (!std::getline(input, countLine)) {
        error = "quantidade de acoes ausente.";
        return false;
    }
    removeCarriageReturn(countLine);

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

    if (header == "AIGE_APPROVED_PLAN_V2") {
        parsedBatch.actionCount = actionCount;
        if (!validApprovedPlanBatchIdentity(parsedBatch, error)) return false;
        if (batchIdentity) *batchIdentity = parsedBatch;
    }
    return true;
}

} // namespace aige
