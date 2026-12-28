#include "aige/ai/ApprovedPlanCoordinator.hpp"
#include "aige/ai/ApprovedPlanDocument.hpp"
#include "aige/ai/ApprovedPlanReceipt.hpp"
#include <fstream>
#include <sstream>
#include <iterator>
#include <system_error>
#include <utility>
namespace aige {
namespace {
bool isMissingPathError(const std::error_code& error) {
    return error == std::errc::no_such_file_or_directory ||
           error == std::errc::not_a_directory;
}
bool moveToRejected(const std::filesystem::path& processingPath,
                    const std::filesystem::path& approvedPath,
                    std::string& error) {
    std::filesystem::path rejectedPath;
    std::string quarantineError;
    if (!quarantineApprovedPlanFile(processingPath, approvedPath, rejectedPath, quarantineError)) {
        error += " Nao foi possivel preservar o plano invalido: " + quarantineError;
        return false;
    }
    return true;
}
}
bool quarantineApprovedPlanFile(const std::filesystem::path& processingPath,
                                const std::filesystem::path& approvedPath,
                                std::filesystem::path& rejectedPath,
                                std::string& error) {
    error.clear();
    rejectedPath.clear();
    if (processingPath.empty() || approvedPath.empty()) {
        error = "caminho vazio ao preservar plano rejeitado.";
        return false;
    }
    for (std::size_t index = 0; index < 10000; ++index) {
        std::filesystem::path candidate = approvedPath;
        if (index == 0) candidate += ".rejected";
        else candidate += ".rejected." + std::to_string(index);
        std::error_code ec;
        const bool candidateExists = std::filesystem::exists(candidate, ec);
        if (ec) {
            error = "nao foi possivel verificar o destino de rejeicao: " + ec.message();
            return false;
        }
        if (candidateExists) continue;
        std::filesystem::rename(processingPath, candidate, ec);
        if (!ec) { rejectedPath = std::move(candidate); return true; }
        if (ec != std::errc::file_exists && ec != std::errc::directory_not_empty) {
            error = "nao foi possivel mover o plano rejeitado: " + ec.message();
            return false;
        }
    }
    error = "limite de arquivos de planos rejeitados atingido.";
    return false;
}
ApprovedPlanPreparation prepareApprovedPlan(const std::filesystem::path& projectRoot) {
    ApprovedPlanPreparation result;
    if (projectRoot.empty()) {
        result.status = ApprovedPlanPrepareStatus::ClaimFailed;
        result.message = "caminho do projeto vazio.";
        return result;
    }
    const auto aiDirectory = projectRoot / ".aige" / "ai";
    const auto approvedPath = aiDirectory / "approved.plan";
    result.processingPath = approvedPath;
    result.processingPath += ".processing";
    const auto receiptPath = aiDirectory / "last_result.txt";
    std::error_code ec;
    const bool aiDirectoryExists = std::filesystem::is_directory(aiDirectory, ec);
    if (isMissingPathError(ec)) { ec.clear(); result.status = ApprovedPlanPrepareStatus::NoWork; return result; }
    if (ec) {
        result.status = ApprovedPlanPrepareStatus::ClaimFailed;
        result.message = "nao foi possivel verificar a fila de planos aprovados: " + ec.message();
        return result;
    }
    if (!aiDirectoryExists) { result.status = ApprovedPlanPrepareStatus::NoWork; return result; }
    const bool processingExists = std::filesystem::is_regular_file(result.processingPath, ec);
    if (isMissingPathError(ec)) ec.clear();
    if (ec) {
        result.status = ApprovedPlanPrepareStatus::RecoveryBlocked;
        result.message = "nao foi possivel verificar o marcador de processamento: " + ec.message();
        return result;
    }
    if (processingExists) {
        std::string recoveryError;
        const auto recovery = recoverApprovedPlanProcessingFile(result.processingPath, receiptPath, recoveryError);
        if (recovery == ApprovedPlanRecoveryResult::Recovered) {
            result.status = ApprovedPlanPrepareStatus::Recovered;
            result.message = "recibo confirmado; marcador temporario removido.";
        } else {
            result.status = ApprovedPlanPrepareStatus::RecoveryBlocked;
            result.message = recoveryError.empty()
                ? "existe um plano interrompido que exige verificacao."
                : recoveryError;
        }
        return result;
    }
    std::string contents;
    std::string claimError;
    const auto claim = claimApprovedPlanFile(approvedPath, result.processingPath, contents, claimError);
    if (claim == ApprovedPlanClaimResult::NoApprovedPlan) {
        result.status = ApprovedPlanPrepareStatus::NoWork;
        return result;
    }
    if (claim == ApprovedPlanClaimResult::ProcessingAlreadyExists) {
        result.status = ApprovedPlanPrepareStatus::RecoveryBlocked;
        result.message = "outro processamento ja reservou o plano.";
        return result;
    }
    if (claim == ApprovedPlanClaimResult::InvalidApprovedPlan) {
        result.status = ApprovedPlanPrepareStatus::InvalidPlan;
        result.message = claimError;
        moveToRejected(result.processingPath, approvedPath, result.message);
        return result;
    }
    if (claim != ApprovedPlanClaimResult::Claimed) {
        result.status = ApprovedPlanPrepareStatus::ClaimFailed;
        result.message = claimError.empty() ? "nao foi possivel reservar o plano aprovado." : claimError;
        return result;
    }
    std::istringstream input(contents);
    std::string parseError;
    if (!readApprovedPlanDocument(input, result.taskId, result.actions, parseError, &result.batchIdentity)) {
        result.status = ApprovedPlanPrepareStatus::InvalidPlan;
        result.message = parseError;
        moveToRejected(result.processingPath, approvedPath, result.message);
        result.taskId.clear();
        result.actions.clear();
        return result;
    }
    if (!approvedPlanSha256(contents, result.contentSha256, result.message)) {
        result.status = ApprovedPlanPrepareStatus::ClaimFailed;
        result.message = "nao foi possivel proteger o plano reservado: " + result.message;
        return result;
    }
    result.hasBatchIdentity = !result.batchIdentity.batchId.empty();
    result.claimedContents = std::move(contents);
    result.status = ApprovedPlanPrepareStatus::Ready;
    return result;
}
bool completeApprovedPlan(const ApprovedPlanPreparation& prepared,
                          const std::filesystem::path& projectRoot,
                          std::string& error) {
    error.clear();
    if (prepared.status != ApprovedPlanPrepareStatus::Ready || prepared.taskId.empty() ||
        prepared.actions.empty() || prepared.processingPath.empty() ||
        prepared.claimedContents.empty() || prepared.contentSha256.size() != 64 || projectRoot.empty()) {
        error = "estado invalido para concluir o plano aprovado.";
        return false;
    }
    const auto expectedProcessingPath = projectRoot / ".aige" / "ai" / "approved.plan.processing";
    if (prepared.processingPath.lexically_normal() != expectedProcessingPath.lexically_normal()) {
        error = "marcador de processamento nao pertence ao projeto informado.";
        return false;
    }
    std::error_code verifyError;
    if (!std::filesystem::is_regular_file(prepared.processingPath, verifyError) || verifyError) {
        error = "marcador reservado desapareceu antes da confirmacao.";
        return false;
    }
    std::ifstream processingInput(prepared.processingPath, std::ios::binary);
    const std::string currentContents((std::istreambuf_iterator<char>(processingInput)),
                                      std::istreambuf_iterator<char>());
    const bool readFailed = processingInput.bad();
    processingInput.close();
    if (readFailed || currentContents != prepared.claimedContents) {
        error = "plano reservado mudou depois da aprovacao ou nao pode ser lido integralmente.";
        return false;
    }
    std::string currentDigest;
    if (!approvedPlanSha256(currentContents, currentDigest, error) ||
        currentDigest != prepared.contentSha256) {
        if (error.empty()) error = "hash do plano reservado nao corresponde ao conteudo aprovado.";
        return false;
    }
    const auto receiptPath = projectRoot / ".aige" / "ai" / "last_result.txt";
    if (!writeApprovedPlanReceipt(receiptPath, prepared.taskId, prepared.actions.size(),
                                  prepared.contentSha256, error)) return false;
    std::error_code ec;
    std::filesystem::remove(prepared.processingPath, ec);
    if (ec || std::filesystem::exists(prepared.processingPath)) {
        error = "recibo publicado, mas nao foi possivel remover o marcador: " +
            (ec ? ec.message() : std::string("arquivo ainda existe"));
        return false;
    }
    return true;
}
} // namespace aige
