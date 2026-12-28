#include "aige/ai/ApprovedPlanBatch.hpp"

#include <algorithm>

namespace aige {
namespace {
bool validIdentifier(const std::string& value, const char* prefix) {
    const std::string expected(prefix);
    return value.size() == expected.size() + 32 &&
        value.compare(0, expected.size(), expected) == 0 &&
        std::all_of(value.begin() + static_cast<std::ptrdiff_t>(expected.size()),
                    value.end(), [](unsigned char ch) {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        });
}
}

bool validApprovedPlanBatchIdentity(
    const ApprovedPlanBatchIdentity& identity, std::string& error) {
    error.clear();
    if (!validIdentifier(identity.taskId, "task-") ||
        !validIdentifier(identity.batchId, "batch-")) {
        error = "identificador de tarefa ou lote invalido.";
        return false;
    }
    if (identity.batchCount == 0 || identity.batchCount > 1000 ||
        identity.batchIndex == 0 || identity.batchIndex > identity.batchCount) {
        error = "indice ou quantidade total de lotes invalida.";
        return false;
    }
    if (identity.actionCount == 0 || identity.actionCount > 100) {
        error = "quantidade de acoes do lote fora do limite do editor.";
        return false;
    }
    return true;
}

bool isFirstApprovedPlanBatch(
    const ApprovedPlanBatchIdentity& candidate, std::string& error) {
    if (!validApprovedPlanBatchIdentity(candidate, error)) return false;
    if (candidate.batchIndex != 1) {
        error = "uma tarefa nova deve comecar pelo lote 1.";
        return false;
    }
    return true;
}

bool isNextApprovedPlanBatch(
    const ApprovedPlanBatchIdentity& candidate,
    const ApprovedPlanBatchIdentity& completed,
    std::string& error) {
    if (!validApprovedPlanBatchIdentity(candidate, error) ||
        !validApprovedPlanBatchIdentity(completed, error)) return false;
    if (candidate.taskId != completed.taskId ||
        candidate.batchId != completed.batchId ||
        candidate.batchCount != completed.batchCount) {
        error = "o lote nao pertence a mesma sequencia aprovada.";
        return false;
    }
    if (completed.batchIndex >= completed.batchCount ||
        candidate.batchIndex != completed.batchIndex + 1) {
        error = "lote fora de sequencia: apenas o proximo lote pode ser aprovado.";
        return false;
    }
    return true;
}

bool sameApprovedPlanBatch(
    const ApprovedPlanBatchIdentity& left,
    const ApprovedPlanBatchIdentity& right) {
    return left.taskId == right.taskId &&
        left.batchId == right.batchId &&
        left.batchIndex == right.batchIndex &&
        left.batchCount == right.batchCount &&
        left.actionCount == right.actionCount;
}

} // namespace aige
