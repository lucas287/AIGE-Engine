#include "aige/ai/ApprovedPlanReceipt.hpp"
#include "aige/ai/ApprovedPlanDocument.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <iterator>
#include <cstdint>
#include <cwchar>
#include <vector>
#include <windows.h>
#include <bcrypt.h>

namespace aige {
namespace {
bool validTaskId(const std::string& taskId) {
    return taskId.size() == 37 && taskId.rfind("task-", 0) == 0 &&
        std::all_of(taskId.begin() + 5, taskId.end(), [](unsigned char ch) {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        });
}
bool validActionCount(std::size_t actionCount) {
    return actionCount >= 1 && actionCount <= 100;
}
bool validSha256(const std::string& digest) {
    return digest.size() == 64 &&
        std::all_of(digest.begin(), digest.end(), [](unsigned char ch) {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        });
}
bool publishReceipt(const std::filesystem::path& destination,
                    const std::string& contents, std::string& error) {
    std::filesystem::path temporary = destination;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) { error = "nao foi possivel criar o recibo temporario."; return false; }
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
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
}

bool approvedPlanSha256(const std::string& contents, std::string& digest, std::string& error) {
    digest.clear();
    error.clear();
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<UCHAR> hashObject;
    std::vector<UCHAR> hashBytes;
    DWORD objectLength = 0;
    DWORD hashLength = 0;
    DWORD returned = 0;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    if (status < 0) { error = "nao foi possivel iniciar SHA-256."; return false; }
    status = BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
        reinterpret_cast<PUCHAR>(&objectLength), sizeof(objectLength), &returned, 0);
    if (status >= 0) status = BCryptGetProperty(algorithm, BCRYPT_HASH_LENGTH,
        reinterpret_cast<PUCHAR>(&hashLength), sizeof(hashLength), &returned, 0);
    if (status < 0 || objectLength == 0 || hashLength != 32) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
        error = "nao foi possivel consultar os parametros SHA-256.";
        return false;
    }
    hashObject.resize(objectLength);
    hashBytes.resize(hashLength);
    status = BCryptCreateHash(algorithm, &hash, hashObject.data(), objectLength, nullptr, 0, 0);
    if (status >= 0 && !contents.empty()) {
        status = BCryptHashData(hash, reinterpret_cast<PUCHAR>(
            const_cast<char*>(contents.data())), static_cast<ULONG>(contents.size()), 0);
    }
    if (status >= 0) status = BCryptFinishHash(hash, hashBytes.data(), hashLength, 0);
    if (hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (status < 0) { error = "falha ao calcular SHA-256 do plano."; return false; }
    static constexpr char hex[] = "0123456789abcdef";
    digest.reserve(64);
    for (UCHAR byte : hashBytes) {
        digest.push_back(hex[(byte >> 4) & 0x0f]);
        digest.push_back(hex[byte & 0x0f]);
    }
    return true;
}

bool writeApprovedPlanReceipt(const std::filesystem::path& destination,
    const std::string& taskId, std::size_t actionCount, std::string& error) {
    error.clear();
    if (!validTaskId(taskId) || !validActionCount(actionCount) || destination.empty()) {
        error = "dados invalidos para confirmar a execucao do plano.";
        return false;
    }
    std::ostringstream output;
    output << "AIGE_RESULT_V1\n" << taskId << "\napplied\n" << actionCount << "\n";
    return publishReceipt(destination, output.str(), error);
}

bool writeApprovedPlanReceipt(const std::filesystem::path& destination,
    const std::string& taskId, std::size_t actionCount,
    const std::string& sha256, std::string& error) {
    error.clear();
    if (!validTaskId(taskId) || !validActionCount(actionCount) ||
        !validSha256(sha256) || destination.empty()) {
        error = "dados invalidos para confirmar a execucao do plano com hash.";
        return false;
    }
    std::ostringstream output;
    output << "AIGE_RESULT_V2\n" << taskId << "\napplied\n"
           << actionCount << "\n" << sha256 << "\n";
    return publishReceipt(destination, output.str(), error);
}

ApprovedPlanClaimResult claimApprovedPlanFile(
    const std::filesystem::path& approvedPlan,
    const std::filesystem::path& processingPlan,
    std::string& contents,
    std::string& error) {
    contents.clear();
    error.clear();
    const std::wstring mutexPrefix = L"Local\\AIGE_ApprovedPlanClaim_";
    if (approvedPlan.empty() || processingPlan.empty()) {
        error = "caminho vazio ao reservar o plano aprovado.";
        return ApprovedPlanClaimResult::ClaimFailed;
    }
    std::error_code pathError;
    const auto absoluteProcessingPath = std::filesystem::absolute(processingPlan, pathError);
    if (pathError) {
        error = "nao foi possivel normalizar o caminho do plano para criar o bloqueio.";
        return ApprovedPlanClaimResult::ClaimFailed;
    }
    const std::wstring normalizedPath = absoluteProcessingPath.lexically_normal().native();
    std::uint64_t pathHash = 1469598103934665603ull;
    for (wchar_t ch : normalizedPath) {
        pathHash ^= static_cast<std::uint64_t>(ch);
        pathHash *= 1099511628211ull;
    }
    wchar_t hashText[17]{};
    swprintf_s(hashText, L"%016llx", static_cast<unsigned long long>(pathHash));
    HANDLE claimMutex = CreateMutexW(nullptr, FALSE, (mutexPrefix + hashText).c_str());
    if (!claimMutex) {
        error = "nao foi possivel criar o bloqueio de reivindicacao do plano.";
        return ApprovedPlanClaimResult::ClaimFailed;
    }
    const DWORD waitResult = WaitForSingleObject(claimMutex, INFINITE);
    if (waitResult != WAIT_OBJECT_0 && waitResult != WAIT_ABANDONED) {
        CloseHandle(claimMutex);
        error = "nao foi possivel adquirir o bloqueio de reivindicacao do plano.";
        return ApprovedPlanClaimResult::ClaimFailed;
    }
    struct ClaimMutexGuard {
        HANDLE handle;
        ~ClaimMutexGuard() { ReleaseMutex(handle); CloseHandle(handle); }
    } claimMutexGuard{claimMutex};

    std::error_code filesystemError;
    if (std::filesystem::exists(processingPlan, filesystemError)) {
        if (filesystemError) {
            error = "nao foi possivel verificar o marcador de processamento.";
            return ApprovedPlanClaimResult::ClaimFailed;
        }
        return ApprovedPlanClaimResult::ProcessingAlreadyExists;
    }
    if (filesystemError) {
        error = "nao foi possivel verificar o marcador de processamento.";
        return ApprovedPlanClaimResult::ClaimFailed;
    }
    if (!std::filesystem::is_regular_file(approvedPlan, filesystemError)) {
        if (filesystemError) {
            error = "nao foi possivel verificar o plano aprovado.";
            return ApprovedPlanClaimResult::ClaimFailed;
        }
        return ApprovedPlanClaimResult::NoApprovedPlan;
    }
    if (!MoveFileExW(approvedPlan.c_str(), processingPlan.c_str(), MOVEFILE_WRITE_THROUGH)) {
        const DWORD winError = GetLastError();
        error = "nao foi possivel reservar o plano para processamento (Windows error " +
            std::to_string(static_cast<unsigned long>(winError)) + ").";
        return ApprovedPlanClaimResult::ClaimFailed;
    }
    const auto size = std::filesystem::file_size(processingPlan, filesystemError);
    if (filesystemError || size == 0 || size > 32 * 1024) {
        error = "arquivo vazio, inacessivel ou maior que 32 KB.";
        return ApprovedPlanClaimResult::InvalidApprovedPlan;
    }
    std::ifstream input(processingPlan, std::ios::binary);
    if (!input) {
        error = "nao foi possivel ler o plano reservado para processamento.";
        return ApprovedPlanClaimResult::InvalidApprovedPlan;
    }
    contents.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    const bool readFailed = input.bad();
    input.close();
    if (readFailed || contents.empty() || contents.size() > 32 * 1024) {
        contents.clear();
        error = "falha ao ler o plano reservado ou tamanho invalido.";
        return ApprovedPlanClaimResult::InvalidApprovedPlan;
    }
    return ApprovedPlanClaimResult::Claimed;
}

ApprovedPlanRecoveryResult recoverApprovedPlanProcessingFile(
    const std::filesystem::path& processingPlan,
    const std::filesystem::path& receipt,
    std::string& error) {
    error.clear();
    std::error_code filesystemError;
    if (!std::filesystem::is_regular_file(processingPlan, filesystemError) || filesystemError)
        return ApprovedPlanRecoveryResult::NoProcessingPlan;

    std::ifstream input(processingPlan, std::ios::binary);
    if (!input) {
        error = "nao foi possivel abrir o plano interrompido.";
        return ApprovedPlanRecoveryResult::InvalidProcessingPlan;
    }
    const std::string contents((std::istreambuf_iterator<char>(input)),
                               std::istreambuf_iterator<char>());
    const bool readFailed = input.bad();
    input.close();
    if (readFailed || contents.empty() || contents.size() > 32 * 1024) {
        error = "nao foi possivel ler o plano interrompido integralmente.";
        return ApprovedPlanRecoveryResult::InvalidProcessingPlan;
    }
    std::istringstream document(contents);
    std::string taskId;
    std::vector<ApprovedPlanAction> actions;
    if (!readApprovedPlanDocument(document, taskId, actions, error)) {
        if (error.empty()) error = "nao foi possivel ler o plano interrompido.";
        return ApprovedPlanRecoveryResult::InvalidProcessingPlan;
    }
    std::string digest;
    if (!approvedPlanSha256(contents, digest, error))
        return ApprovedPlanRecoveryResult::ReceiptMismatch;
    // V2 binds recovery to every byte of the exact claimed plan. V1 remains
    // readable for projects interrupted by older Editor builds.
    if (!approvedPlanReceiptMatches(receipt, taskId, actions.size(), digest) &&
        !approvedPlanReceiptMatches(receipt, taskId, actions.size())) {
        error = "nao existe recibo correspondente ao conteudo exato da tarefa interrompida.";
        return ApprovedPlanRecoveryResult::ReceiptMismatch;
    }
    std::filesystem::remove(processingPlan, filesystemError);
    if (filesystemError || std::filesystem::exists(processingPlan)) {
        error = "nao foi possivel remover o marcador de recuperacao.";
        return ApprovedPlanRecoveryResult::CleanupFailed;
    }
    return ApprovedPlanRecoveryResult::Recovered;
}

bool approvedPlanReceiptMatches(const std::filesystem::path& receipt,
    const std::string& taskId, std::size_t actionCount) {
    if (!validTaskId(taskId) || !validActionCount(actionCount) || receipt.empty()) return false;
    std::ifstream input(receipt, std::ios::binary);
    if (!input) return false;
    std::ostringstream expected;
    expected << "AIGE_RESULT_V1\n" << taskId << "\napplied\n" << actionCount << "\n";
    const std::string actual((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
    return !input.bad() && actual == expected.str();
}

bool approvedPlanReceiptMatches(const std::filesystem::path& receipt,
    const std::string& taskId, std::size_t actionCount, const std::string& sha256) {
    if (!validTaskId(taskId) || !validActionCount(actionCount) ||
        !validSha256(sha256) || receipt.empty()) return false;
    std::ifstream input(receipt, std::ios::binary);
    if (!input) return false;
    std::ostringstream expected;
    expected << "AIGE_RESULT_V2\n" << taskId << "\napplied\n"
             << actionCount << "\n" << sha256 << "\n";
    const std::string actual((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
    return !input.bad() && actual == expected.str();
}
}
