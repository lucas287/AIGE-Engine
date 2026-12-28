#include "aige/ai/ApprovedPlanBatchJournal.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>
#include <windows.h>

namespace aige {
namespace {
bool validDigest(const std::string& digest) {
    return digest.size() == 64 &&
        std::all_of(digest.begin(), digest.end(), [](unsigned char ch) {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        });
}

bool publish(const std::filesystem::path& path, const std::string& contents,
             std::string& error) {
    if (path.empty()) {
        error = "caminho do diario de lotes vazio.";
        return false;
    }
    std::error_code ec;
    if (!path.parent_path().empty())
        std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        error = "nao foi possivel preparar o diario de lotes: " + ec.message();
        return false;
    }
    auto temporary = path;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            error = "nao foi possivel criar o diario temporario de lotes.";
            return false;
        }
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        output.flush();
        if (!output) {
            output.close();
            std::filesystem::remove(temporary, ec);
            error = "nao foi possivel gravar o diario completo de lotes.";
            return false;
        }
    }
    if (!MoveFileExW(temporary.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary, ec);
        error = "nao foi possivel publicar atomicamente o diario de lotes.";
        return false;
    }
    return true;
}

bool writeJournal(const std::filesystem::path& path,
                  const ApprovedPlanBatchJournal& journal,
                  std::string& error) {
    std::string validation;
    if (!validApprovedPlanBatchIdentity(journal.identity, validation) ||
        !validDigest(journal.contentSha256)) {
        error = validation.empty() ? "hash SHA-256 invalido no diario de lotes." : validation;
        return false;
    }
    std::ostringstream out;
    out << "AIGE_BATCH_JOURNAL_V1\n"
        << (journal.state == ApprovedPlanBatchJournalState::Applying ? "applying" : "completed") << '\n'
        << journal.identity.taskId << '\n'
        << journal.identity.batchId << '\n'
        << journal.identity.batchIndex << '\n'
        << journal.identity.batchCount << '\n'
        << journal.identity.actionCount << '\n'
        << journal.contentSha256 << '\n';
    return publish(path, out.str(), error);
}
}

bool readApprovedPlanBatchJournal(const std::filesystem::path& path,
                                  ApprovedPlanBatchJournal& journal,
                                  std::string& error) {
    error.clear();
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "diario de lotes ausente ou inacessivel.";
        return false;
    }
    std::string contents((std::istreambuf_iterator<char>(input)),
                         std::istreambuf_iterator<char>());
    const bool readFailed = input.bad();
    input.close();
    if (readFailed || contents.size() > 4096) {
        error = "diario de lotes ilegivel ou acima do limite.";
        return false;
    }
    std::istringstream in(contents);
    std::string magic, state, taskId, batchId, digest, trailing;
    std::size_t index = 0, count = 0, actions = 0;
    if (!std::getline(in, magic) || !std::getline(in, state) ||
        !std::getline(in, taskId) || !std::getline(in, batchId) ||
        !(in >> index >> count >> actions) || !in.ignore(1, '\n') ||
        !std::getline(in, digest) || std::getline(in, trailing)) {
        error = "formato do diario de lotes invalido.";
        return false;
    }
    if (magic != "AIGE_BATCH_JOURNAL_V1" ||
        (state != "applying" && state != "completed")) {
        error = "versao ou estado do diario de lotes desconhecido.";
        return false;
    }
    ApprovedPlanBatchJournal parsed;
    parsed.identity = {taskId, batchId, index, count, actions};
    parsed.contentSha256 = digest;
    parsed.state = state == "applying"
        ? ApprovedPlanBatchJournalState::Applying
        : ApprovedPlanBatchJournalState::Completed;
    std::string validation;
    if (!validApprovedPlanBatchIdentity(parsed.identity, validation) ||
        !validDigest(parsed.contentSha256)) {
        error = validation.empty() ? "hash SHA-256 invalido no diario de lotes." : validation;
        return false;
    }
    journal = std::move(parsed);
    return true;
}

bool beginApprovedPlanBatch(const std::filesystem::path& path,
                            const ApprovedPlanBatchIdentity& identity,
                            const std::string& contentSha256,
                            std::string& error) {
    error.clear();
    if (!validDigest(contentSha256)) {
        error = "hash SHA-256 invalido para iniciar o lote.";
        return false;
    }
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) {
        error = "nao foi possivel verificar o diario de lotes: " + ec.message();
        return false;
    }
    if (!exists) {
        if (!isFirstApprovedPlanBatch(identity, error)) return false;
    } else {
        ApprovedPlanBatchJournal previous;
        if (!readApprovedPlanBatchJournal(path, previous, error)) return false;
        if (previous.state != ApprovedPlanBatchJournalState::Completed) {
            error = "lote anterior permanece em estado applying; retomada automatica bloqueada.";
            return false;
        }
        const bool previousSequenceFinished =
            previous.identity.batchIndex == previous.identity.batchCount;
        if (previousSequenceFinished) {
            if (!isFirstApprovedPlanBatch(identity, error)) return false;
            if (identity.taskId == previous.identity.taskId ||
                identity.batchId == previous.identity.batchId) {
                error = "uma sequencia concluida nao pode ser reutilizada.";
                return false;
            }
        } else if (!isNextApprovedPlanBatch(identity, previous.identity, error)) {
            return false;
        }
    }
    return writeJournal(path, {identity, contentSha256,
                               ApprovedPlanBatchJournalState::Applying}, error);
}

bool completeApprovedPlanBatch(const std::filesystem::path& path,
                               const ApprovedPlanBatchIdentity& identity,
                               const std::string& contentSha256,
                               std::string& error) {
    error.clear();
    ApprovedPlanBatchJournal current;
    if (!readApprovedPlanBatchJournal(path, current, error)) return false;
    if (current.state != ApprovedPlanBatchJournalState::Applying ||
        !sameApprovedPlanBatch(current.identity, identity) ||
        current.contentSha256 != contentSha256) {
        error = "conclusao nao corresponde exatamente ao lote atualmente em aplicacao.";
        return false;
    }
    current.state = ApprovedPlanBatchJournalState::Completed;
    return writeJournal(path, current, error);
}
} // namespace aige
