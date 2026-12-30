#include "aige/editor/Editor.hpp"
#include "aige/project/Project.hpp"
#include "aige/ai/ApprovedPlanDocument.hpp"
#include "aige/ai/ApprovedPlanAction.hpp"
#include "aige/ai/ApprovedPlanExecutor.hpp"
#include "aige/ai/ApprovedPlanReceipt.hpp"
#include "aige/ai/ApprovedPlanCoordinator.hpp"
#include "aige/ai/ApprovedPlanBatchJournal.hpp"
#include "aige/terrain/Heightfield.hpp"

#include "imgui.h"
#include "imgui_internal.h"
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/common.hpp>
#include <string>
#include <algorithm>
#include <iterator>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>
#include <unordered_map>
#include <cmath>
#include <chrono>
#include <future>
#include <thread>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL.h>

#include "imgui_impl_sdl3.h"
#include "imgui_impl_opengl3.h"

namespace aige {

namespace {
std::string escapeJson(const std::string& value) {
    std::string out;
    for (unsigned char ch : value) {
        if (ch == '"') out += "\\\"";
        else if (ch == '\\') out += "\\\\";
        else if (ch == '\n') out += "\\n";
        else if (ch == '\r') out += "\\r";
        else if (ch == '\t') out += "\\t";
        else if (ch >= 0x20) out += static_cast<char>(ch);
    }
    return out;
}
std::string readJsonString(const std::string& json, const std::string& key) {
    const std::string marker = "\"" + key + "\":";
    size_t p = json.find(marker);
    if (p == std::string::npos) return {};
    p = json.find_first_not_of(" \\t\\r\\n", p + marker.size());
    if (p == std::string::npos || json[p] != '"') return {};
    std::string out;
    bool escaped = false;
    for (++p; p < json.size(); ++p) {
        char ch = json[p];
        if (escaped) { out += ch == 'n' ? '\n' : ch; escaped = false; }
        else if (ch == '\\') escaped = true;
        else if (ch == '"') break;
        else out += ch;
    }
    return out;
}

std::string readJsonValue(const std::string& json, const std::string& key) {
    const std::string marker = "\"" + key + "\":";
    size_t p = json.find(marker);
    if (p == std::string::npos) return {};
    p = json.find_first_not_of(" \t\r\n", p + marker.size());
    if (p == std::string::npos) return {};
    const size_t valueStart = p;
    if (json[p] == '[' || json[p] == '{') {
        const char close = json[p] == '[' ? ']' : '}';
        int depth = 0;
        bool inString = false, escaped = false;
        for (; p < json.size(); ++p) {
            const char ch = json[p];
            if (inString) {
                if (escaped) escaped = false;
                else if (ch == '\\') escaped = true;
                else if (ch == '"') inString = false;
            } else {
                if (ch == '"') inString = true;
                else if (ch == json[valueStart]) ++depth;
                else if (ch == close && --depth == 0) return json.substr(valueStart, p - valueStart + 1);
            }
        }
        return {};
    }
    if (json[p] == '"') {
        bool escaped = false;
        for (++p; p < json.size(); ++p) {
            if (escaped) escaped = false;
            else if (json[p] == '\\') escaped = true;
            else if (json[p] == '"') return json.substr(valueStart, p - valueStart + 1);
        }
        return {};
    }
    while (p < json.size() && json[p] != ',' && json[p] != '}' && json[p] != ']') ++p;
    return json.substr(valueStart, p - valueStart);
}

std::string formatJsonStringArray(const std::string& value) {
    if (value.size() < 2 || value.front() != '[' || value.back() != ']') return value;
    std::ostringstream out;
    size_t pos = 1;
    bool first = true;
    while (pos < value.size() - 1) {
        pos = value.find_first_not_of(" \t\r\n,", pos);
        if (pos == std::string::npos || pos >= value.size() - 1) break;
        if (value[pos] != '"') return value;
        std::string item;
        bool escaped = false;
        for (++pos; pos < value.size(); ++pos) {
            const char ch = value[pos];
            if (escaped) { item += ch; escaped = false; }
            else if (ch == '\\') escaped = true;
            else if (ch == '"') { ++pos; break; }
            else item += ch;
        }
        if (!first) out << " e ";
        out << item;
        first = false;
    }
    return first ? "nenhum objeto identificado" : out.str();
}

std::string formatOverlapDepth(const std::string& value) {
    if (value.size() < 2 || value.front() != '[' || value.back() != ']') return value;
    std::string values = value.substr(1, value.size() - 2);
    std::istringstream input(values);
    double x = 0.0, y = 0.0, z = 0.0;
    char comma1 = 0, comma2 = 0;
    if (!(input >> x >> comma1 >> y >> comma2 >> z) || comma1 != ',' || comma2 != ',') return value;
    std::ostringstream out;
    out << "X=" << x << ", Y=" << y << ", Z=" << z;
    return out.str();
}

std::string formatSpatialWarnings(const std::string& json) {
    const std::string warnings = readJsonValue(json, "spatial_warnings");
    if (warnings.empty()) return {};

    std::ostringstream out;
    const size_t arrayStart = warnings.find('[');
    if (arrayStart == std::string::npos) return "Avisos espaciais em formato invalido.";

    size_t pos = arrayStart + 1;
    int count = 0;
    while (pos < warnings.size()) {
        pos = warnings.find_first_not_of(" \t\r\n,", pos);
        if (pos == std::string::npos || warnings[pos] == ']') break;
        if (warnings[pos] != '{') return "Avisos espaciais em formato invalido.";

        const size_t objectStart = pos;
        int depth = 0;
        bool inString = false;
        bool escaped = false;
        for (; pos < warnings.size(); ++pos) {
            const char ch = warnings[pos];
            if (inString) {
                if (escaped) escaped = false;
                else if (ch == '\\') escaped = true;
                else if (ch == '"') inString = false;
            } else {
                if (ch == '"') inString = true;
                else if (ch == '{') ++depth;
                else if (ch == '}') {
                    --depth;
                    if (depth == 0) { ++pos; break; }
                }
            }
        }
        if (depth != 0) return "Avisos espaciais incompletos ou invalidos.";

        const std::string item = warnings.substr(objectStart, pos - objectStart);
        ++count;
        out << "\n[ATENCAO] " << readJsonString(item, "code") << "\n";
        const std::string message = readJsonString(item, "message");
        if (!message.empty()) out << message << "\n";
        const std::string primitive = readJsonString(item, "primitive");
        if (!primitive.empty()) out << "Forma geometrica: " << primitive << "\n";
        const std::string entities = readJsonValue(item, "entities");
        if (!entities.empty()) out << "Objetos envolvidos: " << entities << "\n";
        const std::string overlap = readJsonValue(item, "overlap_depth");
        if (!overlap.empty()) out << "Profundidade da sobreposicao (X, Y, Z): " << overlap << "\n";
        const std::string approximation = readJsonString(item, "approximation");
        if (!approximation.empty()) out << "Limite da verificacao: " << approximation << "\n";
        const std::string axes = readJsonValue(item, "axes");
        if (!axes.empty()) out << "Eixos afetados: " << formatJsonStringArray(axes) << "\n";
        const std::string visualHalfExtents = readJsonValue(item, "visual_half_extents");
        if (!visualHalfExtents.empty()) out << "Meia-extensao visual: " << visualHalfExtents << "\n";
        const std::string colliderHalfExtent = readJsonValue(item, "collider_half_extent");
        if (!colliderHalfExtent.empty()) out << "Meia-extensao do colisor: " << colliderHalfExtent << "\n";
        pos = warnings.find_first_not_of(" \t\r\n,", pos);
        if (pos == std::string::npos || warnings[pos] == ']') break;
    }

    if (count == 0) return "Nenhuma sobreposicao significativa entre colisores estaticos foi detectada.";
    std::ostringstream summary;
    summary << count << " aviso(s) espacial(is) encontrado(s). Revise antes de aprovar a construcao.\n"
            << out.str();
    return summary.str();
}

std::string formatConstructionReport(const std::string& json) {
    const std::string report = readJsonValue(json, "construction_report");
    if (report.empty()) return {};

    const std::string status = readJsonString(report, "status");
    const std::string actionCount = readJsonValue(report, "action_count");
    const std::string warningCount = readJsonValue(report, "spatial_warning_count");
    std::ostringstream out;
    out << (status == "review_required" ? "REVISAO NECESSARIA" : "VERIFICACOES CONCLUIDAS") << "\n";
    if (!actionCount.empty()) out << "Acoes planejadas: " << actionCount << "\n";
    if (!warningCount.empty()) out << "Avisos espaciais: " << warningCount << "\n";

    const std::string checks = readJsonValue(report, "checks");
    const size_t arrayStart = checks.find('[');
    if (arrayStart != std::string::npos) {
        size_t pos = arrayStart + 1;
        while (pos < checks.size()) {
            pos = checks.find_first_not_of(" \t\r\n,", pos);
            if (pos == std::string::npos || checks[pos] == ']') break;
            if (checks[pos] != '{') break;
            const size_t start = pos;
            int depth = 0;
            bool inString = false, escaped = false;
            for (; pos < checks.size(); ++pos) {
                const char ch = checks[pos];
                if (inString) {
                    if (escaped) escaped = false;
                    else if (ch == '\\') escaped = true;
                    else if (ch == '"') inString = false;
                } else {
                    if (ch == '"') inString = true;
                    else if (ch == '{') ++depth;
                    else if (ch == '}' && --depth == 0) { ++pos; break; }
                }
            }
            if (depth != 0) break;
            const std::string item = checks.substr(start, pos - start);
            const std::string checkStatus = readJsonString(item, "status");
            const std::string code = readJsonString(item, "code");
            const std::string message = readJsonString(item, "message");
            out << (checkStatus == "warning" ? "[REVISAR] " : "[OK] ") << code;
            if (!message.empty()) out << ": " << message;
            out << "\n";
        }
    }
    const std::string scope = readJsonString(report, "scope");
    if (!scope.empty()) out << "\nEscopo: " << scope;
    return out.str();
}

std::string formatProjectCheck(const std::string& json) {
    if (json.rfind("Orquestrador HTTP", 0) == 0) return json;
    std::ostringstream out;
    const std::string testStatus = readJsonString(json, "test_status");
    out << "TESTES DA ENGINE: "
        << (testStatus == "passed" ? "APROVADOS" : testStatus == "failed" ? "FALHARAM" : "STATUS INDISPONIVEL")
        << "\n";

    const size_t findingsKey = json.find("\"findings\"");
    if (findingsKey == std::string::npos) {
        out << "\nA resposta nao trouxe a lista de problemas estruturais.";
        return out.str();
    }
    const size_t arrayStart = json.find('[', findingsKey);
    if (arrayStart == std::string::npos) {
        out << "\nLista de problemas em formato invalido.";
        return out.str();
    }

    int count = 0;
    size_t pos = arrayStart + 1;
    while (pos < json.size()) {
        pos = json.find_first_not_of(" \t\r\n,", pos);
        if (pos == std::string::npos || json[pos] == ']') break;
        if (json[pos] != '{') break;
        const size_t objectStart = pos;
        int depth = 0;
        bool inString = false, escaped = false;
        for (; pos < json.size(); ++pos) {
            const char ch = json[pos];
            if (inString) {
                if (escaped) escaped = false;
                else if (ch == '\\') escaped = true;
                else if (ch == '"') inString = false;
            } else {
                if (ch == '"') inString = true;
                else if (ch == '{') ++depth;
                else if (ch == '}') {
                    --depth;
                    if (depth == 0) { ++pos; break; }
                }
            }
        }
        if (depth != 0) break;
        const std::string item = json.substr(objectStart, pos - objectStart);
        ++count;
        const std::string severity = readJsonString(item, "severity");
        const std::string code = readJsonString(item, "code");
        const std::string name = readJsonString(item, "entity_name");
        const std::string path = readJsonString(item, "path");
        const std::string message = readJsonString(item, "message");
        const std::string recommendation = readJsonString(item, "recommendation");
        out << "\n[" << (severity.empty() ? "info" : severity) << "] " << (code.empty() ? "diagnostico" : code);
        if (!name.empty()) out << " — " << name;
        if (!path.empty()) out << "\nCena: " << path;
        if (!message.empty()) out << "\n" << message;
        if (!recommendation.empty()) out << "\nProximo passo: " << recommendation;
        const std::string preview = readJsonValue(item, "repair_preview");
        if (!preview.empty() && preview != "null") {
            const std::string component = readJsonString(preview, "component");
            const std::string field = readJsonString(preview, "field");
            const std::string current = readJsonValue(preview, "current");
            const std::string suggested = readJsonValue(preview, "suggested");
            const std::string reason = readJsonString(preview, "reason");
            out << "\nProposta (nao aplicada): ";
            if (!component.empty()) out << component << ".";
            out << (field.empty() ? "revisao sugerida" : field);
            if (!current.empty()) out << "\nValor atual: " << current;
            if (!suggested.empty() && suggested != "null") out << "\nValor sugerido: " << suggested;
            else if (suggested == "null") out << "\nValor sugerido: precisa ser definido conforme o objeto.";
            if (!reason.empty()) out << "\nMotivo: " << reason;
            out << "\nExige aprovacao manual.";
        }
        pos = json.find_first_not_of(" \t\r\n,", pos);
        if (pos == std::string::npos || json[pos] == ']') break;
    }
    if (count == 0) out << "\nNenhum problema estrutural foi encontrado.";
    out << "\n\nNenhuma alteracao foi aplicada ao projeto por esta analise.";
    return out.str();
}

std::string formatRepairCheck(const std::string& json) {
    if (json.rfind("Orquestrador HTTP", 0) == 0) return json;
    const std::string testRun = readJsonValue(json, "test_run");
    if (testRun.empty()) return json.substr(0, 12000);

    std::ostringstream out;
    const std::string status = readJsonString(testRun, "status");
    const std::string suite = readJsonString(testRun, "suite");
    out << "RESULTADO DOS TESTES: "
        << (status == "passed" ? "APROVADOS" : status == "failed" ? "FALHARAM" : "INDEFINIDO")
        << "\nSuite: " << suite
        << " | codigo de saida: " << readJsonValue(testRun, "exit_code")
        << " | duracao: " << readJsonValue(testRun, "duration_seconds") << " s\n";

    const std::string build = readJsonValue(testRun, "build");
    if (!build.empty()) {
        const std::string buildStatus = readJsonString(build, "status");
        out << "BUILD: "
            << (buildStatus == "passed" ? "APROVADO" : buildStatus == "failed" ? "FALHOU" : "INDEFINIDO");
        const std::string failedPhase = readJsonString(build, "phase");
        if (!failedPhase.empty()) out << " | etapa: " << failedPhase;
        const std::string buildDuration = readJsonValue(build, "duration_seconds");
        if (!buildDuration.empty()) out << " | duracao: " << buildDuration << " s";
        out << "\n";
        const std::string phases = readJsonValue(build, "phases");
        const size_t phaseArray = phases.find('[');
        if (phaseArray != std::string::npos) {
            size_t pos = phaseArray + 1;
            while (pos < phases.size()) {
                pos = phases.find_first_not_of(" \t\r\n,", pos);
                if (pos == std::string::npos || phases[pos] == ']') break;
                if (phases[pos] != '{') break;
                const size_t objectStart = pos;
                int depth = 0;
                bool inString = false;
                bool escaped = false;
                size_t end = pos;
                for (; end < phases.size(); ++end) {
                    const char ch = phases[end];
                    if (inString) {
                        if (escaped) escaped = false;
                        else if (ch == '\\') escaped = true;
                        else if (ch == '"') inString = false;
                    } else {
                        if (ch == '"') inString = true;
                        else if (ch == '{') ++depth;
                        else if (ch == '}' && --depth == 0) { ++end; break; }
                    }
                }
                if (depth != 0 || end > phases.size()) break;
                const std::string item = phases.substr(objectStart, end - objectStart);
                out << " - " << readJsonString(item, "phase") << ": "
                    << readJsonString(item, "status") << "\n";
                pos = end;
            }
        }
    }

    const std::string summary = readJsonValue(testRun, "test_summary");
    const std::string counts = readJsonValue(summary, "counts");
    if (!counts.empty()) {
        out << "Aprovados: " << readJsonValue(counts, "passed")
            << " | Falhas: " << readJsonValue(counts, "failed")
            << " | Nao executados: " << readJsonValue(counts, "not run")
            << " | Timeouts: " << readJsonValue(counts, "timeout") << "\n";
    }

    const std::string cases = readJsonValue(summary, "test_cases");
    const size_t arrayStart = cases.find('[');
    if (arrayStart != std::string::npos) {
        size_t pos = arrayStart + 1;
        int shown = 0;
        while (pos < cases.size() && shown < 30) {
            pos = cases.find_first_not_of(" \t\r\n,", pos);
            if (pos == std::string::npos || cases[pos] == ']') break;
            if (cases[pos] != '{') break;
            const size_t objectStart = pos;
            int depth = 0;
            bool inString = false;
            bool escaped = false;
            size_t end = pos;
            for (; end < cases.size(); ++end) {
                const char ch = cases[end];
                if (inString) {
                    if (escaped) escaped = false;
                    else if (ch == '\\') escaped = true;
                    else if (ch == '"') inString = false;
                } else {
                    if (ch == '"') inString = true;
                    else if (ch == '{') ++depth;
                    else if (ch == '}' && --depth == 0) { ++end; break; }
                }
            }
            if (depth != 0 || end > cases.size()) break;
            const std::string item = cases.substr(objectStart, end - objectStart);
            const std::string name = readJsonString(item, "name");
            const std::string testStatus = readJsonString(item, "status");
            out << " - " << (name.empty() ? "Teste sem nome" : name)
                << ": " << (testStatus.empty() ? "status desconhecido" : testStatus);
            const std::string duration = readJsonValue(item, "duration_seconds");
            if (!duration.empty() && duration != "null") out << " (" << duration << " s)";
            out << "\n";
            ++shown;
            pos = end;
        }
    }

    std::string proposal = readJsonValue(json, "proposal");
    if (proposal.empty()) proposal = readJsonValue(json, "next_proposal");
    const std::string preview = readJsonValue(proposal, "preview");
    const size_t previewArray = preview.find('[');
    if (previewArray != std::string::npos) {
        out << "\nALTERACOES PROPOSTAS (revisar antes de aprovar):\n";
        size_t pos = previewArray + 1;
        int shown = 0;
        while (pos < preview.size() && shown < 20) {
            pos = preview.find_first_not_of(" \t\r\n,", pos);
            if (pos == std::string::npos || preview[pos] == ']') break;
            if (preview[pos] != '{') break;
            const size_t objectStart = pos;
            int depth = 0;
            bool inString = false;
            bool escaped = false;
            size_t end = pos;
            for (; end < preview.size(); ++end) {
                const char ch = preview[end];
                if (inString) {
                    if (escaped) escaped = false;
                    else if (ch == '\\') escaped = true;
                    else if (ch == '"') inString = false;
                } else {
                    if (ch == '"') inString = true;
                    else if (ch == '{') ++depth;
                    else if (ch == '}' && --depth == 0) { ++end; break; }
                }
            }
            if (depth != 0 || end > preview.size()) break;
            const std::string item = preview.substr(objectStart, end - objectStart);
            out << "\nArquivo: " << readJsonString(item, "path") << "\n";
            const std::string reason = readJsonString(item, "reason");
            if (!reason.empty()) out << "Motivo: " << reason << "\n";
            std::string diff = readJsonString(item, "diff");
            if (diff.size() > 12000) {
                diff.resize(12000);
                diff += "\n[diff truncado na visualizacao]";
            }
            if (!diff.empty()) out << diff << "\n";
            ++shown;
            pos = end;
        }
    }

    const std::string iteration = readJsonValue(json, "iteration");
    const std::string maxIterations = readJsonValue(json, "max_iterations");
    if (!iteration.empty() && !maxIterations.empty()) {
        out << "\nTentativa de reparo: " << iteration << " de " << maxIterations << "\n";
    }

    const std::string diagnosis = readJsonValue(json, "diagnosis");
    const std::string diagnosisSummary = readJsonString(diagnosis, "summary");
    const std::string diagnosisMessage = readJsonString(diagnosis, "message");
    if (!diagnosisSummary.empty()) out << "\nANALISE DA IA: " << diagnosisSummary << "\n";
    else if (!diagnosisMessage.empty()) out << "\nANALISE DA IA: " << diagnosisMessage << "\n";
    const std::string proposalStatus = readJsonString(proposal, "status");
    if (!proposalStatus.empty()) out << "\nPROPOSTA DE CORRECAO: " << proposalStatus << "\n";
    const std::string proposalSummary = readJsonString(proposal, "summary");
    if (!proposalSummary.empty()) out << proposalSummary << "\n";
    out << "\nNenhum arquivo e alterado sem aprovacao explicita.";
    return out.str();
}

std::string formatRepairHistory(const std::string& json) {
    const size_t itemsKey = json.find("\"items\"");
    if (itemsKey == std::string::npos) return "Resposta do historico invalida.";
    const size_t arrayStart = json.find('[', itemsKey);
    if (arrayStart == std::string::npos) return "Resposta do historico invalida.";

    std::ostringstream out;
    size_t pos = arrayStart + 1;
    int index = 0;
    while (pos < json.size()) {
        pos = json.find_first_not_of(" \t\r\n,", pos);
        if (pos == std::string::npos || json[pos] == ']') break;
        if (json[pos] != '{') return "Formato de historico invalido.";

        const size_t objectStart = pos;
        int depth = 0;
        bool inString = false;
        bool escaped = false;
        size_t end = pos;
        for (; end < json.size(); ++end) {
            const char ch = json[end];
            if (inString) {
                if (escaped) escaped = false;
                else if (ch == '\\') escaped = true;
                else if (ch == '"') inString = false;
            } else {
                if (ch == '"') inString = true;
                else if (ch == '{') ++depth;
                else if (ch == '}') {
                    --depth;
                    if (depth == 0) { ++end; break; }
                }
            }
        }
        if (depth != 0 || end > json.size()) return "Historico incompleto ou invalido.";

        const std::string item = json.substr(objectStart, end - objectStart);
        const std::string id = readJsonString(item, "repair_id");
        if (id.empty()) return "Registro de historico sem identificador.";
        ++index;
        out << index << ". " << readJsonString(item, "status")
            << " | suite: " << readJsonString(item, "suite") << "\n";
        out << "   " << readJsonString(item, "summary") << "\n";
        out << "   Criado: " << readJsonString(item, "created_at")
            << " | ultimo teste: " << readJsonString(item, "last_test_status") << "\n";
        const size_t exitCode = item.find("\"last_test_exit_code\":");
        if (exitCode != std::string::npos) {
            const std::string exitCodeMarker = "\"last_test_exit_code\":";
            const size_t valueStart = item.find_first_not_of(" \t\r\n", exitCode + exitCodeMarker.size());
            if (valueStart != std::string::npos) {
                size_t valueEnd = item.find_first_of(",}", valueStart);
                out << "   Codigo do ultimo teste: "
                    << item.substr(valueStart, valueEnd == std::string::npos ? std::string::npos : valueEnd - valueStart)
                    << "\n";
            }
        }
        pos = end;
    }
    if (index == 0) return "Nenhuma tentativa de correcao registrada.";
    return out.str();
}
bool postOrchestrator(const std::wstring& path, const std::string& body,
                      std::string& response, std::string& error,
                      const wchar_t* method = L"POST") {
    HINTERNET session = WinHttpOpen(L"AIGE-Editor/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { error = "Nao foi possivel iniciar WinHTTP."; return false; }
    WinHttpSetTimeouts(session, 3000, 3000, 5000, 1500000);
    HINTERNET connection = WinHttpConnect(session, L"127.0.0.1", 8765, 0);
    if (!connection) {
        error = "Orquestrador nao encontrado em 127.0.0.1:8765.";
        WinHttpCloseHandle(session); return false;
    }
    HINTERNET request = WinHttpOpenRequest(connection, method, path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!request) {
        error = "Falha ao abrir requisicao HTTP.";
        WinHttpCloseHandle(connection); WinHttpCloseHandle(session); return false;
    }
    const wchar_t* headers = L"Content-Type: application/json\r\n";
    BOOL ok = WinHttpSendRequest(request, headers, static_cast<DWORD>(-1L),
        const_cast<char*>(body.data()), static_cast<DWORD>(body.size()),
        static_cast<DWORD>(body.size()), 0);
    if (ok) ok = WinHttpReceiveResponse(request, nullptr);
    DWORD status = 0, statusSize = sizeof(status);
    if (ok) WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX);
    while (ok) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available) || available == 0) break;
        size_t old = response.size();
        response.resize(old + available);
        DWORD received = 0;
        if (!WinHttpReadData(request, response.data() + old, available, &received)) { ok = FALSE; break; }
        response.resize(old + received);
    }
    WinHttpCloseHandle(request); WinHttpCloseHandle(connection); WinHttpCloseHandle(session);
    if (!ok) { error = "Falha na comunicacao HTTP com o Orquestrador."; return false; }
    if (status < 200 || status >= 300) {
        error = "Orquestrador HTTP " + std::to_string(status) + ": " + response.substr(0, 400);
        return false;
    }
    return true;
}

std::string pollOrchestratorTask(const std::string& taskId) {
    for (int attempt = 0; attempt < 40; ++attempt) {
        std::string response, error;
        const std::wstring endpoint = L"/api/tasks/" +
            std::wstring(taskId.begin(), taskId.end());
        if (!postOrchestrator(endpoint, "", response, error, L"GET")) return error;
        const std::string status = readJsonString(response, "status");
        if (status == "applied") return "APPLIED";
        if (status != "approved") {
            return "Estado inesperado da tarefa: " + response.substr(0, 300);
        }
        const std::string verification = readJsonValue(response, "staged_batch_verification");
        if (readJsonValue(verification, "verified") == "true") {
            const std::string published = readJsonValue(response, "published_batch");
            const std::string batchIndex = readJsonValue(published, "batch_index");
            const std::string batchCount = readJsonValue(published, "batch_count");
            if (!batchIndex.empty() && !batchCount.empty() && batchIndex != batchCount) {
                return "BATCH_READY:" + batchIndex + ":" + batchCount;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    return "TIMEOUT";
}
}

bool Editor::initialize(Window& window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    ImGui::StyleColorsDark();

    // AIGE visual system: graphite surfaces, restrained violet accents and
    // consistent spacing across the native editor panels.
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(12.0f, 11.0f);
    style.FramePadding = ImVec2(9.0f, 6.0f);
    style.ItemSpacing = ImVec2(9.0f, 7.0f);
    style.ItemInnerSpacing = ImVec2(7.0f, 5.0f);
    style.IndentSpacing = 18.0f;
    style.ScrollbarSize = 13.0f;
    style.GrabMinSize = 10.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;
    style.WindowRounding = 8.0f;
    style.ChildRounding = 7.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 7.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 5.0f;
    style.TabRounding = 6.0f;
    style.WindowTitleAlign = ImVec2(0.04f, 0.5f);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text]                  = ImVec4(0.93f, 0.93f, 0.97f, 1.00f);
    colors[ImGuiCol_TextDisabled]          = ImVec4(0.48f, 0.49f, 0.57f, 1.00f);
    colors[ImGuiCol_WindowBg]              = ImVec4(0.055f, 0.060f, 0.085f, 1.00f);
    colors[ImGuiCol_ChildBg]               = ImVec4(0.075f, 0.080f, 0.110f, 0.96f);
    colors[ImGuiCol_PopupBg]               = ImVec4(0.085f, 0.090f, 0.125f, 0.98f);
    colors[ImGuiCol_Border]                = ImVec4(0.18f, 0.19f, 0.25f, 0.85f);
    colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg]               = ImVec4(0.105f, 0.110f, 0.155f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.16f, 0.15f, 0.23f, 1.00f);
    colors[ImGuiCol_FrameBgActive]         = ImVec4(0.20f, 0.17f, 0.31f, 1.00f);
    colors[ImGuiCol_TitleBg]               = ImVec4(0.065f, 0.070f, 0.100f, 1.00f);
    colors[ImGuiCol_TitleBgActive]         = ImVec4(0.105f, 0.090f, 0.165f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed]      = ImVec4(0.065f, 0.070f, 0.100f, 0.75f);
    colors[ImGuiCol_MenuBarBg]             = ImVec4(0.075f, 0.080f, 0.115f, 1.00f);
    colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.045f, 0.050f, 0.070f, 0.65f);
    colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.23f, 0.23f, 0.31f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.34f, 0.30f, 0.47f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive]   = ImVec4(0.46f, 0.38f, 0.68f, 1.00f);
    colors[ImGuiCol_CheckMark]             = ImVec4(0.68f, 0.59f, 1.00f, 1.00f);
    colors[ImGuiCol_SliderGrab]            = ImVec4(0.53f, 0.43f, 0.88f, 1.00f);
    colors[ImGuiCol_SliderGrabActive]      = ImVec4(0.69f, 0.59f, 1.00f, 1.00f);
    colors[ImGuiCol_Button]                = ImVec4(0.25f, 0.20f, 0.40f, 1.00f);
    colors[ImGuiCol_ButtonHovered]         = ImVec4(0.37f, 0.29f, 0.58f, 1.00f);
    colors[ImGuiCol_ButtonActive]          = ImVec4(0.46f, 0.36f, 0.70f, 1.00f);
    colors[ImGuiCol_Header]                = ImVec4(0.22f, 0.18f, 0.35f, 1.00f);
    colors[ImGuiCol_HeaderHovered]         = ImVec4(0.33f, 0.26f, 0.52f, 1.00f);
    colors[ImGuiCol_HeaderActive]          = ImVec4(0.40f, 0.31f, 0.63f, 1.00f);
    colors[ImGuiCol_Separator]             = ImVec4(0.20f, 0.21f, 0.28f, 0.85f);
    colors[ImGuiCol_SeparatorHovered]      = ImVec4(0.52f, 0.43f, 0.82f, 0.78f);
    colors[ImGuiCol_SeparatorActive]       = ImVec4(0.62f, 0.52f, 0.95f, 1.00f);
    colors[ImGuiCol_ResizeGrip]            = ImVec4(0.48f, 0.39f, 0.76f, 0.20f);
    colors[ImGuiCol_ResizeGripHovered]     = ImVec4(0.58f, 0.47f, 0.90f, 0.65f);
    colors[ImGuiCol_ResizeGripActive]      = ImVec4(0.68f, 0.57f, 1.00f, 0.90f);
    colors[ImGuiCol_Tab]                   = ImVec4(0.105f, 0.110f, 0.155f, 1.00f);
    colors[ImGuiCol_TabHovered]            = ImVec4(0.38f, 0.30f, 0.59f, 1.00f);
    colors[ImGuiCol_DockingPreview]        = ImVec4(0.58f, 0.48f, 0.95f, 0.55f);
    colors[ImGuiCol_DockingEmptyBg]        = ImVec4(0.045f, 0.050f, 0.070f, 1.00f);

    if (!ImGui_ImplSDL3_InitForOpenGL(window.native(), window.context())) {
        ImGui::DestroyContext();
        return false;
    }

    if (!ImGui_ImplOpenGL3_Init("#version 330 core")) {
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    nativeWindow_ = window.native();
    char* preferencePath = SDL_GetPrefPath("AIGE", "AIGE");
    if (preferencePath) {
        recentProjectsFile_ = std::string(preferencePath) + "recent_projects.txt";
        SDL_free(preferencePath);
        recentProjects_.load(recentProjectsFile_);
    }
    initialized_ = true;
    return true;
}

void Editor::beginFrame() {
    if (!initialized_) return;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void SDLCALL Editor::onFileDialogResult(
    void* userdata,
    const char* const* filelist,
    int filter
) {
    (void)filter;
    auto* stateHandle = static_cast<std::shared_ptr<DialogState>*>(userdata);
    if (!stateHandle) return;

    std::shared_ptr<DialogState> state = std::move(*stateHandle);
    delete stateHandle;
    if (!state) return;

    std::lock_guard<std::mutex> lock(state->mutex);
    state->failed = (filelist == nullptr);
    state->error = filelist == nullptr ? SDL_GetError() : "";
    state->path.clear();
    if (filelist && filelist[0]) state->path = filelist[0];
    state->ready = true;
}

void Editor::requestOpenSceneDialog() {
    static const SDL_DialogFileFilter filters[] = {
        {"AIGE Scene", "aige;scene"}
    };

    const auto state = dialogState_;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->action != DialogAction::None) {
            statusMessage_ = "Ja existe um dialogo de arquivos aberto.";
            return;
        }
        state->action = DialogAction::OpenScene;
        state->ready = false;
        state->failed = false;
        state->path.clear();
        state->error.clear();
    }

    SDL_ShowOpenFileDialog(
        onFileDialogResult,
        new std::shared_ptr<DialogState>(state),
        nativeWindow_,
        filters,
        1,
        currentScenePath_.empty() ? nullptr : currentScenePath_.c_str(),
        false
    );
    statusMessage_ = "Selecione uma cena .aige ou .scene para abrir.";
}

void Editor::requestOpenProjectDialog() {
    static const SDL_DialogFileFilter filters[] = {
        {"AIGE Project", "aige"}
    };
    const auto state = dialogState_;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->action != DialogAction::None) {
            statusMessage_ = "Ja existe um dialogo de arquivos aberto.";
            return;
        }
        state->action = DialogAction::OpenProject;
        state->ready = false;
        state->failed = false;
        state->path.clear();
        state->error.clear();
    }
    SDL_ShowOpenFileDialog(
        onFileDialogResult,
        new std::shared_ptr<DialogState>(state),
        nativeWindow_,
        filters,
        1,
        nullptr,
        false
    );
    statusMessage_ = "Selecione o arquivo project.aige do projeto.";
}

void Editor::requestSaveSceneDialog() {
    if (playModeEnabled_) {
        statusMessage_ = "Pare o jogo antes de salvar a cena.";
        return;
    }
    static const SDL_DialogFileFilter filters[] = {
        {"AIGE Scene", "aige;scene"}
    };

    const auto state = dialogState_;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->action != DialogAction::None && !state->ready) {
            statusMessage_ = "Ja existe um dialogo de arquivos aberto.";
            return;
        }
        state->action = DialogAction::SaveScene;
        state->ready = false;
        state->failed = false;
        state->path.clear();
        state->error.clear();
    }

    SDL_ShowSaveFileDialog(
        onFileDialogResult,
        new std::shared_ptr<DialogState>(state),
        nativeWindow_,
        filters,
        1,
        currentScenePath_.empty() ? nullptr : currentScenePath_.c_str()
    );
    statusMessage_ = "Escolha onde salvar a cena.";
}

void Editor::requestImportAssetDialog() {
    static const SDL_DialogFileFilter filters[] = {
        {"Arquivos suportados pela AIGE", "obj;gltf;glb;fbx;png;jpg;jpeg;tga;bmp;hdr;wav;ogg;mp3;flac;aigematerial;mat;lua"}
    };

    const auto state = dialogState_;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->action != DialogAction::None && !state->ready) {
            statusMessage_ = "Ja existe um dialogo de arquivos aberto.";
            return;
        }
        state->action = DialogAction::ImportAsset;
        state->ready = false;
        state->failed = false;
        state->path.clear();
        state->error.clear();
    }

    SDL_ShowOpenFileDialog(onFileDialogResult,
        new std::shared_ptr<DialogState>(state), nativeWindow_,
        filters, 1, nullptr, false);
    statusMessage_ = "Selecione um arquivo para importar para Assets.";
}

void Editor::processFileDialogResult(Scene& scene) {
    const auto state = dialogState_;
    DialogAction action = DialogAction::None;
    std::string path;
    std::string error;
    bool failed = false;

    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->ready) return;
        action = state->action;
        path = state->path;
        error = state->error;
        failed = state->failed;
        state->action = DialogAction::None;
        state->ready = false;
        state->failed = false;
        state->path.clear();
        state->error.clear();
    }

    if (failed) {
        if (closeAfterSave_) closeAfterSave_ = false;
        statusMessage_ = "Erro no dialogo de arquivos: " +
            (error.empty() ? std::string("erro desconhecido") : error);
        return;
    }
    if (path.empty()) {
        if (action == DialogAction::SaveScene && closeAfterSave_) closeAfterSave_ = false;
        statusMessage_ = "Operacao cancelada.";
        return;
    }

    if (action == DialogAction::ImportAsset) {
        if (!hasProject_) {
            statusMessage_ = "Abra um projeto antes de importar assets.";
            return;
        }
        std::filesystem::path importedRelativePath;
        std::string importError;
        if (AssetRegistry::importFile(path, currentProject_.assetsPath(), importedRelativePath, &importError, true)) {
            assetsRefreshRequested_ = true;
            statusMessage_ = "Asset importado: " + importedRelativePath.generic_string();
        } else {
            statusMessage_ = "Falha ao importar asset: " + importError;
        }
        return;
    }

    if (action == DialogAction::SaveScene) {
        const bool saved = saveSceneToPath(scene, path);
        if (closeAfterSave_) {
            closeAfterSave_ = false;
            if (saved) closeRequested_ = true;
        }
        return;
    }

    if (action == DialogAction::OpenScene || action == DialogAction::OpenProject) {
        if (sceneDirty_) {
            pendingOpenPath_ = path;
            pendingOpenIsProject_ = action == DialogAction::OpenProject;
            confirmOpenDiscard_ = true;
            ImGui::OpenPopup("Alteracoes nao salvas");
            statusMessage_ = "A cena atual possui alteracoes nao salvas.";
            return;
        }

        if (action == DialogAction::OpenProject) openProjectFromPath(scene, path);
        else loadSceneFromPath(scene, path);
    }
}

bool Editor::createProjectFromForm(Scene& scene) {
    if (playModeEnabled_) stopPlayMode(scene);
    if (sceneDirty_) {
        statusMessage_ = "Salve a cena atual antes de criar outro projeto.";
        return false;
    }
    Project created;
    std::string error;
    if (!Project::createInParent(newProjectLocation_, newProjectName_, created, &error)) {
        statusMessage_ = "Nao foi possivel criar o projeto: " + error;
        return false;
    }

    Scene initialScene;
    addDefaultSceneRigForApprovedPlan(initialScene, {});
    initialScene.createEntity("First Entity");
    const std::string scenePath = (created.rootPath() / created.defaultScene()).string();
    if (!initialScene.saveToFile(scenePath)) {
        statusMessage_ = "Projeto criado, mas nao foi possivel criar a cena inicial.";
        return false;
    }

    currentProject_ = std::move(created);
    hasProject_ = true;
    assetsRefreshRequested_ = true;
    scene = std::move(initialScene);
    physicsWorld_.clear();
    scriptSystem_.stop();
    playModeEnabled_ = false;
    physicsSimulationEnabled_ = false;
    currentScenePath_ = scenePath;
    sceneDirty_ = false;
    selectedEntity_ = InvalidEntity;
    undoHistory_.clear();
    redoHistory_.clear();
    recentProjects_.add(currentProject_.configPath());
    if (!recentProjectsFile_.empty()) recentProjects_.save(recentProjectsFile_);
    statusMessage_ = "Projeto criado e aberto: " + currentProject_.name();
    return true;
}

bool Editor::openProjectFromPath(Scene& scene, const std::string& path) {
    if (playModeEnabled_) stopPlayMode(scene);
    Project opened;
    std::string error;
    if (!Project::open(path, opened, &error)) {
        statusMessage_ = "Nao foi possivel abrir o projeto: " + error;
        return false;
    }

    const std::string scenePath = (opened.rootPath() / opened.defaultScene()).string();
    Scene projectScene;
    if (std::filesystem::exists(scenePath)) {
        if (!projectScene.loadFromFile(scenePath)) {
            statusMessage_ = "Projeto valido, mas a cena inicial nao pode ser carregada.";
            return false;
        }
    } else {
        addDefaultSceneRigForApprovedPlan(projectScene, {});
        projectScene.createEntity("First Entity");
        if (!projectScene.saveToFile(scenePath)) {
            statusMessage_ = "Nao foi possivel criar a cena inicial do projeto.";
            return false;
        }
    }

    currentProject_ = std::move(opened);
    hasProject_ = true;
    assetsRefreshRequested_ = true;
    scene = std::move(projectScene);
    physicsWorld_.clear();
    scriptSystem_.stop();
    playModeEnabled_ = false;
    physicsSimulationEnabled_ = false;
    currentScenePath_ = scenePath;
    sceneDirty_ = false;
    selectedEntity_ = InvalidEntity;
    undoHistory_.clear();
    redoHistory_.clear();
    recentProjects_.add(currentProject_.configPath());
    if (!recentProjectsFile_.empty()) recentProjects_.save(recentProjectsFile_);
    statusMessage_ = "Projeto aberto: " + currentProject_.name();
    return true;
}

bool Editor::loadPendingAiTask(const std::string& taskId) {
    const auto invalidTask = [&]() {
        statusMessage_ = "A tarefa recebida pelo Launcher possui um identificador invalido."; 
        return false;
    };
    if (!hasProject_ || taskId.size() != 37 || taskId.rfind("task-", 0) != 0) return invalidTask();
    for (size_t index = 5; index < taskId.size(); ++index) {
        if (!std::isxdigit(static_cast<unsigned char>(taskId[index]))) return invalidTask();
    }

    std::string response, error;
    const std::wstring endpoint = L"/api/tasks/" + std::wstring(taskId.begin(), taskId.end());
    if (!postOrchestrator(endpoint, "", response, error, L"GET")) {
        statusMessage_ = "Nao foi possivel carregar o plano gerado pelo Launcher: " + error;
        return false;
    }
    if (readJsonString(response, "status") != "planned") {
        statusMessage_ = "A tarefa do Launcher nao possui um plano pendente para revisao."; 
        return false;
    }
    const std::string plan = readJsonValue(response, "plan");
    if (plan.empty() || plan == "[]") {
        statusMessage_ = "A tarefa do Launcher nao contem acoes para revisar."; 
        return false;
    }

    std::error_code pathError;
    const auto taskRoot = std::filesystem::weakly_canonical(
        std::filesystem::path(readJsonString(response, "project_root")), pathError);
    if (pathError || taskRoot.empty()) {
        statusMessage_ = "Nao foi possivel validar o projeto associado ao plano."; 
        return false;
    }
    const auto editorRoot = std::filesystem::weakly_canonical(currentProject_.rootPath(), pathError);
    if (pathError || editorRoot.empty()) {
        statusMessage_ = "Nao foi possivel validar o projeto aberto no Editor."; 
        return false;
    }
    auto normalize = [](std::filesystem::path value) {
        std::string text = value.lexically_normal().generic_string();
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return text;
    };
    if (normalize(taskRoot) != normalize(editorRoot)) {
        statusMessage_ = "O plano pertence a outro projeto. Abra o projeto correto antes de revisar."; 
        return false;
    }

    const std::string provider = readJsonString(response, "provider");
    if (provider == "openai") aiProvider_ = 0;
    else if (provider == "ollama") aiProvider_ = 1;
    else if (provider == "gemini") aiProvider_ = 2;
    else if (provider == "mock") aiProvider_ = 3;
    aiTaskId_ = taskId;
    aiPlanPreview_ = response;
    aiPlanApproved_ = false;
    aiNextBatchReady_ = false;
    aiJobStatus_ = "Plano gerado pelo Launcher. Revise as acoes e aprove no Editor para aplicar."; 
    statusMessage_ = aiJobStatus_;
    return true;
}

bool Editor::saveSceneToPath(Scene& scene, const std::string& path) {
    if (playModeEnabled_) {
        statusMessage_ = "Pare o jogo antes de salvar a cena.";
        return false;
    }
    if (path.empty()) return false;

    std::filesystem::path scenePath(path);
    if (scenePath.extension().empty()) {
        scenePath += ".aige";
    }

    const std::string normalizedPath = scenePath.string();
    if (!scene.saveToFile(normalizedPath)) {
        statusMessage_ = "Erro ao salvar a cena: " + normalizedPath;
        return false;
    }

    currentScenePath_ = normalizedPath;
    sceneDirty_ = false;
    statusMessage_ = "Cena salva: " + currentScenePath_;
    return true;
}

bool Editor::loadSceneFromPath(Scene& scene, const std::string& path) {
    if (playModeEnabled_) stopPlayMode(scene);
    if (path.empty()) return false;

    if (!scene.loadFromFile(path)) {
        statusMessage_ = "Nao foi possivel abrir: " + path;
        return false;
    }

    currentScenePath_ = path;
    physicsWorld_.clear();
    scriptSystem_.stop();
    playModeEnabled_ = false;
    physicsSimulationEnabled_ = false;
    sceneDirty_ = false;
    selectedEntity_ = InvalidEntity;
    undoHistory_.clear();
    redoHistory_.clear();
    statusMessage_ = "Cena carregada: " + currentScenePath_;
    return true;
}

void Editor::pushUndo(Scene& scene) {
    undoHistory_.push_back(scene.createSnapshot());
    if (undoHistory_.size() > 100) undoHistory_.erase(undoHistory_.begin());
    redoHistory_.clear();
}

void Editor::pushUndo(Scene& scene, EntityId entity, const Transform& previousTransform) {
    SceneSnapshot snapshot = scene.createSnapshot();
    for (SceneSnapshotEntity& item : snapshot.entities) {
        if (item.id == entity) {
            item.transform = previousTransform;
            break;
        }
    }
    undoHistory_.push_back(snapshot);
    if (undoHistory_.size() > 100) undoHistory_.erase(undoHistory_.begin());
    redoHistory_.clear();
}

void Editor::pushUndo(Scene& scene, EntityId entity, const CameraComponent& previousCamera) {
    SceneSnapshot snapshot = scene.createSnapshot();
    for (SceneSnapshotEntity& item : snapshot.entities) {
        if (item.id == entity) {
            item.camera = previousCamera;
            item.hasCamera = true;
            break;
        }
    }
    undoHistory_.push_back(std::move(snapshot));
    if (undoHistory_.size() > 100) undoHistory_.erase(undoHistory_.begin());
    redoHistory_.clear();
}

void Editor::pushUndo(Scene& scene, EntityId entity, const DirectionalLightComponent& previousLight) {
    SceneSnapshot snapshot = scene.createSnapshot();
    for (SceneSnapshotEntity& item : snapshot.entities) {
        if (item.id == entity) {
            item.directionalLight = previousLight;
            item.hasDirectionalLight = true;
            break;
        }
    }
    undoHistory_.push_back(std::move(snapshot));
    if (undoHistory_.size() > 100) undoHistory_.erase(undoHistory_.begin());
    redoHistory_.clear();
}

void Editor::undo(Scene& scene) {
    if (undoHistory_.empty()) {
        statusMessage_ = "Nada para desfazer.";
        return;
    }
    redoHistory_.push_back(scene.createSnapshot());
    const SceneSnapshot previous = undoHistory_.back();
    undoHistory_.pop_back();
    if (scene.restoreSnapshot(previous)) {
        sceneDirty_ = true;
        if (!scene.exists(selectedEntity_)) selectedEntity_ = InvalidEntity;
        statusMessage_ = "Acao desfeita (Ctrl+Z).";
    } else {
        statusMessage_ = "Falha ao desfazer a acao.";
    }
}

void Editor::redo(Scene& scene) {
    if (redoHistory_.empty()) {
        statusMessage_ = "Nada para refazer.";
        return;
    }
    undoHistory_.push_back(scene.createSnapshot());
    const SceneSnapshot next = redoHistory_.back();
    redoHistory_.pop_back();
    if (scene.restoreSnapshot(next)) {
        sceneDirty_ = true;
        if (!scene.exists(selectedEntity_)) selectedEntity_ = InvalidEntity;
        statusMessage_ = "Acao refeita (Ctrl+Y).";
    } else {
        statusMessage_ = "Falha ao refazer a acao.";
    }
}

bool Editor::handleCloseRequest(Scene& scene) {
    if (playModeEnabled_) stopPlayMode(scene);
    return handleCloseRequest();
}

bool Editor::handleCloseRequest() {
    if (closeRequested_ || closeConfirmationOpen_) return true;
    if (sceneDirty_) {
        closeConfirmationOpen_ = true;
        closePopupRequested_ = true;
    } else {
        closeRequested_ = true;
    }
    return true;
}

void Editor::drawMenuBar(Scene& scene) {
    processFileDialogResult(scene);

    drawProjectDialog(scene);
    drawProjectSettingsDialog();

    if (closePopupRequested_) {
        ImGui::OpenPopup("Sair da AIGE");
        closePopupRequested_ = false;
    }
    if (ImGui::BeginPopupModal("Sair da AIGE", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("A cena atual possui alteracoes que ainda nao foram salvas.");
        ImGui::TextWrapped("Como deseja sair do editor?");
        if (ImGui::Button("Salvar e sair")) {
            closeConfirmationOpen_ = false;
            if (currentScenePath_.empty()) {
                closeAfterSave_ = true;
                requestSaveSceneDialog();
            } else if (saveSceneToPath(scene, currentScenePath_)) {
                closeRequested_ = true;
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Sair sem salvar")) {
            closeConfirmationOpen_ = false;
            closeRequested_ = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Continuar editando")) {
            closeConfirmationOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (ImGui::BeginPopupModal("Alteracoes nao salvas", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("A cena atual tem alteracoes que ainda nao foram salvas.");
        ImGui::TextWrapped("Deseja descartar essas alteracoes e continuar?");
        if (ImGui::Button("Descartar e continuar")) {
            const std::string path = pendingOpenPath_;
            const bool openProject = pendingOpenIsProject_;
            pendingOpenPath_.clear();
            pendingOpenIsProject_ = false;
            confirmOpenDiscard_ = false;
            ImGui::CloseCurrentPopup();
            if (openProject) openProjectFromPath(scene, path);
            else loadSceneFromPath(scene, path);
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar")) {
            pendingOpenPath_.clear();
            pendingOpenIsProject_ = false;
            confirmOpenDiscard_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantTextInput && !io.WantCaptureKeyboard &&
        ImGui::IsKeyPressed(ImGuiKey_F6, false)) {
        if (!playModeEnabled_ && hasProject_) {
            startPlayMode(scene);
        } else if (playModeEnabled_ && io.KeyShift) {
            stopPlayMode(scene);
        }
    }
    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Z, false)) undo(scene);
    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Y, false)) redo(scene);

    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
        if (currentScenePath_.empty()) {
            requestSaveSceneDialog();
        } else {
            saveSceneToPath(scene, currentScenePath_);
        }
    }
    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_O, false)) {
        requestOpenSceneDialog();
    }

    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_D, false)) {
        duplicateSelectedEntity(scene);
    }

    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Executar")) {
            if (!playModeEnabled_) {
                if (ImGui::MenuItem("Iniciar jogo", "F6", false, hasProject_)) {
                    startPlayMode(scene);
                }
            } else if (ImGui::MenuItem("Parar jogo", "Shift+F6")) {
                stopPlayMode(scene);
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Arquivo")) {
            if (ImGui::MenuItem("Salvar cena", "Ctrl+S")) {
                if (currentScenePath_.empty()) requestSaveSceneDialog();
                else saveSceneToPath(scene, currentScenePath_);
            }
            if (ImGui::MenuItem("Salvar cena como...")) {
                requestSaveSceneDialog();
            }
            if (ImGui::MenuItem("Abrir cena...", "Ctrl+O")) {
                requestOpenSceneDialog();
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Novo projeto...")) {
                createProjectPopupRequested_ = true;
            }
            if (ImGui::MenuItem("Abrir projeto...")) {
                requestOpenProjectDialog();
            }
            ImGui::BeginDisabled(!hasProject_);
            if (ImGui::MenuItem("Configuracoes do projeto...")) {
                std::snprintf(projectSettingsName_, sizeof(projectSettingsName_), "%s", currentProject_.name().c_str());
                std::snprintf(projectSettingsScene_, sizeof(projectSettingsScene_), "%s", currentProject_.defaultScene().c_str());
                projectSettingsPopupRequested_ = true;
            }
            ImGui::EndDisabled();
            if (ImGui::BeginMenu("Projetos recentes", !recentProjects_.entries().empty())) {
                for (const auto& recentPath : recentProjects_.entries()) {
                    const std::string label = recentPath.parent_path().filename().string();
                    if (ImGui::MenuItem(label.c_str())) {
                        if (sceneDirty_) {
                            pendingOpenPath_ = recentPath.string();
                            pendingOpenIsProject_ = true;
                            confirmOpenDiscard_ = true;
                            ImGui::OpenPopup("Alteracoes nao salvas");
                        } else {
                            openProjectFromPath(scene, recentPath.string());
                        }
                    }
                }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Sair")) handleCloseRequest(scene);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Editar")) {
            if (ImGui::MenuItem("Desfazer", "Ctrl+Z", false, !undoHistory_.empty())) undo(scene);
            if (ImGui::MenuItem("Refazer", "Ctrl+Y", false, !redoHistory_.empty())) redo(scene);
            ImGui::Separator();
            ImGui::MenuItem("Preferencias", nullptr, false, false);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("IA")) {
            if (ImGui::MenuItem("Abrir Criar com IA", nullptr, aiPanelOpen_)) aiPanelOpen_ = !aiPanelOpen_;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Ajuda")) {
            if (ImGui::MenuItem("Atalhos do teclado")) {
                ImGui::OpenPopup("Atalhos do teclado");
            }
            ImGui::Separator();
            ImGui::MenuItem("Documentacao", nullptr, false, false);
            ImGui::MenuItem("Sobre a AIGE", nullptr, false, false);
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    if (ImGui::BeginPopupModal("Atalhos do teclado", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Arquivo e edicao");
        ImGui::BulletText("Ctrl+S  - Salvar cena");
        ImGui::BulletText("Ctrl+O  - Abrir cena");
        ImGui::BulletText("Ctrl+Z  - Desfazer");
        ImGui::BulletText("Ctrl+Y  - Refazer");
        ImGui::BulletText("Ctrl+D  - Duplicar objeto selecionado");
        ImGui::Separator();
        ImGui::TextUnformatted("Hierarquia e objetos");
        ImGui::BulletText("Ctrl+F  - Focar pesquisa da Hierarquia");
        ImGui::BulletText("Setas para cima/baixo  - Navegar pelos objetos");
        ImGui::BulletText("F2  - Renomear objeto selecionado");
        ImGui::BulletText("Delete  - Excluir objeto selecionado");
        ImGui::Separator();
        ImGui::TextUnformatted("Transformacao e Assets");
        ImGui::BulletText("Ctrl+1  - Mover");
        ImGui::BulletText("Ctrl+2  - Rotacionar");
        ImGui::BulletText("Ctrl+3  - Escalar");
        ImGui::BulletText("Setas e Page Up/Down  - Ajustar transformacao");
        ImGui::BulletText("F5  - Atualizar lista de Assets");
        ImGui::Separator();
        if (ImGui::Button("Fechar")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Editor::drawProjectDialog(Scene& scene) {
    if (createProjectPopupRequested_) {
        ImGui::OpenPopup("Criar projeto AIGE");
        createProjectPopupRequested_ = false;
    }
    if (ImGui::BeginPopupModal("Criar projeto AIGE", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Crie a estrutura inicial do seu jogo.");
        ImGui::SetNextItemWidth(420.0f);
        ImGui::InputText("Nome do projeto", newProjectName_, sizeof(newProjectName_));
        ImGui::SetNextItemWidth(420.0f);
        ImGui::InputText("Pasta onde salvar os projetos", newProjectLocation_, sizeof(newProjectLocation_));
        ImGui::TextDisabled("Cada projeto sera criado em uma subpasta com o nome informado. Voce pode manter varios projetos nesta mesma pasta.");
        if (ImGui::Button("Criar e abrir", ImVec2(150, 0))) {
            if (createProjectFromForm(scene)) ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Editor::drawProjectSettingsDialog() {
    if (projectSettingsPopupRequested_) {
        ImGui::OpenPopup("Configuracoes do projeto");
        projectSettingsPopupRequested_ = false;
    }
    if (ImGui::BeginPopupModal("Configuracoes do projeto", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Edite os dados principais do projeto atual.");
        ImGui::SetNextItemWidth(420.0f);
        ImGui::InputText("Nome do projeto", projectSettingsName_, sizeof(projectSettingsName_));
        ImGui::SetNextItemWidth(420.0f);
        ImGui::InputText("Cena inicial", projectSettingsScene_, sizeof(projectSettingsScene_));
        ImGui::TextDisabled("O caminho da cena deve ser relativo a pasta do projeto e terminar em .aige.");
        if (ImGui::Button("Salvar configuracoes", ImVec2(180, 0))) {
            Project updated = currentProject_;
            std::string error;
            if (!updated.setName(projectSettingsName_)) {
                statusMessage_ = "Nome do projeto invalido.";
            } else if (!updated.setDefaultScene(projectSettingsScene_)) {
                statusMessage_ = "Caminho da cena inicial invalido.";
            } else if (!std::filesystem::is_regular_file(updated.rootPath() / updated.defaultScene())) {
                statusMessage_ = "A cena inicial informada nao existe no projeto.";
            } else if (!updated.save(&error)) {
                statusMessage_ = "Falha ao salvar configuracoes: " + error;
            } else {
                currentProject_ = std::move(updated);
                statusMessage_ = "Configuracoes do projeto salvas.";
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void Editor::duplicateSelectedEntity(Scene& scene) {
    if (selectedEntity_ == InvalidEntity || !scene.exists(selectedEntity_)) return;

    const NameComponent* sourceName = scene.name(selectedEntity_);
    if (!sourceName) return;
    const std::string sourceBaseName = sourceName->value;

    constexpr std::size_t maxNameLength = 127;
    const std::string baseName = sourceBaseName.substr(0, maxNameLength - 5) + " Copy";
    std::string duplicateName = baseName;
    unsigned int suffix = 2;

    const auto nameExists = [&scene](const std::string& candidate) {
        for (const EntityId id : scene.entities()) {
            const NameComponent* name = scene.name(id);
            if (name && name->value == candidate) return true;
        }
        return false;
    };

    while (nameExists(duplicateName)) {
        const std::string suffixText = " " + std::to_string(suffix++);
        duplicateName = baseName.substr(0, maxNameLength - suffixText.size()) + suffixText;
    }

    pushUndo(scene);
    const EntityId duplicate = scene.duplicateEntity(selectedEntity_, duplicateName);
    if (duplicate == InvalidEntity) {
        statusMessage_ = "Nao foi possivel duplicar o objeto selecionado.";
        return;
    }

    if (TransformComponent* duplicatedTransform = scene.transform(duplicate)) {
        duplicatedTransform->value.position.x = glm::clamp(
            duplicatedTransform->value.position.x + 1.0f, -1000000.0f, 1000000.0f
        );
    }

    sceneDirty_ = true;
    selectedEntity_ = duplicate;
    statusMessage_ = "Objeto duplicado com seus componentes: " + duplicateName;
}

void Editor::drawHierarchy(Scene& scene) {
    ImGui::Begin("Hierarquia###Hierarchy");

    ImGui::Text("Cena atual");
    ImGui::Separator();

    const float actionSpacing = ImGui::GetStyle().ItemSpacing.x;
    const float actionWidth = (ImGui::GetContentRegionAvail().x - actionSpacing * 2.0f) / 3.0f;
    if (ImGui::Button("+ Criar", ImVec2(actionWidth, 0))) {
        const std::string newName = "Entity " + std::to_string(scene.entities().size() + 1);
        pushUndo(scene);
        selectedEntity_ = scene.createEntity(newName);
        sceneDirty_ = true;
        statusMessage_ = "Objeto criado: " + newName;
    }
    ImGui::SameLine();
    const bool canDeleteSelection =
        selectedEntity_ != InvalidEntity && scene.exists(selectedEntity_);
    if (!canDeleteSelection) ImGui::BeginDisabled();
    if (ImGui::Button("Duplicar", ImVec2(actionWidth, 0)) && canDeleteSelection) {
        duplicateSelectedEntity(scene);
    }
    ImGui::SameLine();
    if (ImGui::Button("Excluir", ImVec2(actionWidth, 0)) && canDeleteSelection) {
        pushUndo(scene);
        scene.destroyEntity(selectedEntity_);
        physicsWorld_.removeBody(selectedEntity_);
        sceneDirty_ = true;
        selectedEntity_ = InvalidEntity;
        statusMessage_ = "Objeto excluido.";
    }
    if (!canDeleteSelection) ImGui::EndDisabled();

    ImGui::Separator();
    const float clearButtonWidth =
        ImGui::CalcTextSize("Limpar").x + ImGui::GetStyle().FramePadding.x * 2.0f;
    const float filterWidth = ImGui::GetContentRegionAvail().x -
        (hierarchyFilter_[0] != '\0'
            ? clearButtonWidth + ImGui::GetStyle().ItemSpacing.x
            : 0.0f);
    ImGui::SetNextItemWidth(std::max(1.0f, filterWidth));
    if (focusHierarchyFilter_) {
        ImGui::SetKeyboardFocusHere();
        focusHierarchyFilter_ = false;
    }
    ImGui::InputTextWithHint("##hierarchy_filter", "Filtrar objetos...", hierarchyFilter_, sizeof(hierarchyFilter_));
    if (hierarchyFilter_[0] != '\0') {
        ImGui::SameLine();
        if (ImGui::Button("Limpar")) hierarchyFilter_[0] = '\0';
    }

    std::string filter = hierarchyFilter_;
    std::transform(filter.begin(), filter.end(), filter.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    std::vector<EntityId> visibleEntities;
    visibleEntities.reserve(scene.entities().size());
    for (const EntityId id : scene.entities()) {
        const NameComponent* entityName = scene.name(id);
        if (!entityName) continue;

        std::string searchableName = entityName->value;
        std::transform(searchableName.begin(), searchableName.end(), searchableName.begin(),
            [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (!filter.empty() && searchableName.find(filter) == std::string::npos) continue;
        visibleEntities.push_back(id);
    }

    if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput &&
        !ImGui::IsAnyItemActive() && !visibleEntities.empty()) {
        const bool moveUp = ImGui::IsKeyPressed(ImGuiKey_UpArrow, false);
        const bool moveDown = ImGui::IsKeyPressed(ImGuiKey_DownArrow, false);
        if (moveUp || moveDown) {
            auto current = std::find(visibleEntities.begin(), visibleEntities.end(), selectedEntity_);
            if (current == visibleEntities.end()) {
                selectedEntity_ = moveDown ? visibleEntities.front() : visibleEntities.back();
            } else if (moveDown && std::next(current) != visibleEntities.end()) {
                selectedEntity_ = *std::next(current);
            } else if (moveUp && current != visibleEntities.begin()) {
                selectedEntity_ = *std::prev(current);
            }
        }
    }

    std::size_t visibleCount = 0;
    for (const EntityId id : visibleEntities) {
        const NameComponent* entityName = scene.name(id);
        if (!entityName) continue;

        ++visibleCount;
        ImGui::PushID(static_cast<int>(id));
        const bool selected = selectedEntity_ == id;
        if (ImGui::Selectable(entityName->value.c_str(), selected)) {
            selectedEntity_ = id;
        }
        ImGui::PopID();
    }

    if (!filter.empty() && visibleCount == 0) {
        ImGui::TextDisabled("Nenhum objeto encontrado.");
    }

    ImGui::TextDisabled("Exibindo %zu de %zu objetos", visibleCount, scene.entities().size());

    if (!scene.exists(selectedEntity_)) {
        selectedEntity_ = InvalidEntity;
    }

    ImGui::End();
}

void Editor::drawInspector(Scene& scene) {
    ImGui::Begin("Inspetor###Inspector");

    if (selectedEntity_ == InvalidEntity || !scene.exists(selectedEntity_)) {
        ImGui::Text("Nenhum objeto selecionado");
        ImGui::Separator();
        ImGui::Text("Selecione um objeto na Hierarquia.");
        ImGui::End();
        return;
    }

    const NameComponent* entityName = scene.name(selectedEntity_);
    TransformComponent* transform = scene.transform(selectedEntity_);

    ImGui::Text("Objeto selecionado");
    char nameBuffer[128]{};
    if (entityName) {
        std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", entityName->value.c_str());
    }
    ImGui::SetNextItemWidth(-1.0f);
    if (focusSelectedName_) {
        ImGui::SetKeyboardFocusHere();
        focusSelectedName_ = false;
    }
    const bool nameChanged = ImGui::InputText("Nome", nameBuffer, sizeof(nameBuffer));
    if (ImGui::IsItemActivated()) pushUndo(scene);
    if (nameChanged) {
        if (scene.renameEntity(selectedEntity_, nameBuffer)) {
            sceneDirty_ = true;
            statusMessage_ = std::string("Objeto renomeado para: ") + nameBuffer;
        }
    }

    std::string componentSummary = "Transformacao";
    const auto addComponentLabel = [&componentSummary](const char* label) {
        componentSummary += "  |  ";
        componentSummary += label;
    };
    if (scene.mesh(selectedEntity_)) addComponentLabel("Malha");
    if (scene.camera(selectedEntity_)) addComponentLabel("Camera");
    if (scene.directionalLight(selectedEntity_)) addComponentLabel("Luz");
    if (scene.physics(selectedEntity_)) addComponentLabel("Fisica");
    if (scene.interactable(selectedEntity_)) addComponentLabel("Interacao");
    if (scene.script(selectedEntity_)) addComponentLabel("Lua");
    if (scene.terrain(selectedEntity_)) addComponentLabel("Terreno");
    ImGui::TextDisabled("Componentes: %s", componentSummary.c_str());
    ImGui::Separator();

    ImGui::Text("Ferramenta de transformacao");
    const float toolSpacing = ImGui::GetStyle().ItemSpacing.x;
    const float toolWidth = std::max(
        1.0f, (ImGui::GetContentRegionAvail().x - toolSpacing * 2.0f) / 3.0f);
    if (ImGui::Selectable("Mover", transformMode_ == 0, 0, ImVec2(toolWidth, 0))) {
        transformMode_ = 0;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Atalho: Ctrl+1");
    ImGui::SameLine();
    if (ImGui::Selectable("Rotacionar", transformMode_ == 1, 0, ImVec2(toolWidth, 0))) {
        transformMode_ = 1;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Atalho: Ctrl+2");
    ImGui::SameLine();
    if (ImGui::Selectable("Escala", transformMode_ == 2, 0, ImVec2(toolWidth, 0))) {
        transformMode_ = 2;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Atalho: Ctrl+3");

    const char* modeName = transformMode_ == 0 ? "Mover" :
                           transformMode_ == 1 ? "Rotacionar" : "Escala";
    ImGui::Text("Modo ativo: %s", modeName);
    ImGui::TextDisabled("Setas: X/Z | PageUp/PageDown: Y");
    ImGui::TextDisabled("F: enquadrar objeto selecionado na camera");
    if (ImGui::Button("Enquadrar na camera", ImVec2(-1, 0))) focusRequest_ = true;

    if (transform && ImGui::CollapsingHeader("Transformacao", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Separator();

        if (ImGui::Button("Redefinir transformacao")) {
            const Transform defaults{};
            const Transform& current = transform->value;
            const bool changed =
                current.position != defaults.position ||
                current.rotationEuler != defaults.rotationEuler ||
                current.scale != defaults.scale;
            if (changed) {
                pushUndo(scene, selectedEntity_, current);
                transform->value = defaults;
                sceneDirty_ = true;
                statusMessage_ = "Transformacao redefinida.";
            }
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Posicao 0 | Rotacao 0 | Escala 1");

        constexpr float maxPosition = 1000000.0f;
        constexpr float maxRotationDegrees = 360000.0f;
        constexpr float minScale = 0.01f;
        constexpr float maxScale = 100.0f;

        const Transform previousPosition = transform->value;
        ImGui::DragFloat3("Posicao", glm::value_ptr(transform->value.position),
                          0.05f, -maxPosition, maxPosition, "%.3f");
        if (ImGui::IsItemActivated()) pushUndo(scene, selectedEntity_, previousPosition);
        if (ImGui::IsItemActive()) sceneDirty_ = true;

        const bool selectedIsRamp = scene.physics(selectedEntity_) &&
            scene.physics(selectedEntity_)->isRamp;
        const Transform previousRotation = transform->value;
        glm::vec3 rotationDegrees = glm::degrees(transform->value.rotationEuler);
        ImGui::BeginDisabled(selectedIsRamp);
        if (ImGui::DragFloat3("Rotacao", glm::value_ptr(rotationDegrees),
                              0.5f, -maxRotationDegrees, maxRotationDegrees, "%.2f")) {
            transform->value.rotationEuler = glm::radians(rotationDegrees);
        }
        ImGui::EndDisabled();
        if (selectedIsRamp) ImGui::TextDisabled("Rampas usam orientacao pelos eixos X/Z no painel Physics.");
        if (ImGui::IsItemActivated()) pushUndo(scene, selectedEntity_, previousRotation);
        if (ImGui::IsItemActive() && !selectedIsRamp) sceneDirty_ = true;

        const Transform previousScale = transform->value;
        ImGui::DragFloat3("Escala", glm::value_ptr(transform->value.scale),
                          0.05f, minScale, maxScale, "%.3f");
        if (ImGui::IsItemActivated()) pushUndo(scene, selectedEntity_, previousScale);
        if (ImGui::IsItemActive()) sceneDirty_ = true;
    }

    if (ImGui::CollapsingHeader("Terreno procedural")) {
    ImGui::Separator();

    if (const TerrainComponent* terrain = scene.terrain(selectedEntity_)) {
        ImGui::Text("Terreno atual: %u x %u", terrain->width, terrain->depth);
        ImGui::TextDisabled("Amostras: %zu | Celula: %.2f", terrain->samples.size(), terrain->cellSize);
    } else {
        ImGui::TextDisabled("Este objeto ainda nao possui terreno.");
    }

    ImGui::TextWrapped("Gere uma superficie de altura com ruido deterministico. O terreno sera salvo junto com a cena.");
    ImGui::SetNextItemWidth(130.0f);
    ImGui::InputInt("Largura (vertices)", &terrainWidth_);
    ImGui::SetNextItemWidth(130.0f);
    ImGui::InputInt("Profundidade (vertices)", &terrainDepth_);
    terrainWidth_ = std::clamp(terrainWidth_, 2, 1024);
    terrainDepth_ = std::clamp(terrainDepth_, 2, 1024);
    while (static_cast<std::uint64_t>(terrainWidth_) * static_cast<std::uint64_t>(terrainDepth_) >
           Heightfield::MaxSamples) {
        if (terrainDepth_ >= terrainWidth_) --terrainDepth_;
        else --terrainWidth_;
    }
    ImGui::SetNextItemWidth(130.0f);
    ImGui::DragFloat("Tamanho da celula", &terrainCellSize_, 0.05f, 0.1f, 100.0f, "%.2f");
    terrainCellSize_ = glm::clamp(terrainCellSize_, 0.1f, 100.0f);
    ImGui::SetNextItemWidth(130.0f);
    ImGui::DragFloat("Amplitude", &terrainAmplitude_, 0.1f, 0.0f, 1000.0f, "%.2f");
    terrainAmplitude_ = glm::clamp(terrainAmplitude_, 0.0f, 1000.0f);
    ImGui::SetNextItemWidth(130.0f);
    ImGui::DragFloat("Frequencia", &terrainFrequency_, 0.005f, 0.001f, 10.0f, "%.3f");
    terrainFrequency_ = glm::clamp(terrainFrequency_, 0.001f, 10.0f);
    ImGui::SetNextItemWidth(130.0f);
    ImGui::InputInt("Semente", &terrainSeed_);
    terrainSeed_ = std::max(0, terrainSeed_);
    ImGui::SetNextItemWidth(130.0f);
    ImGui::SliderInt("Camadas de ruido", &terrainOctaves_, 1, 8);

    if (ImGui::Button("Gerar / atualizar terreno", ImVec2(-1.0f, 0.0f))) {
        Heightfield generated;
        const glm::vec2 origin(
            -0.5f * static_cast<float>(terrainWidth_ - 1) * terrainCellSize_,
            -0.5f * static_cast<float>(terrainDepth_ - 1) * terrainCellSize_);
        if (Heightfield::generate(
                static_cast<std::uint32_t>(terrainWidth_),
                static_cast<std::uint32_t>(terrainDepth_),
                terrainCellSize_, origin,
                static_cast<std::uint32_t>(terrainSeed_),
                terrainAmplitude_, terrainFrequency_,
                static_cast<std::uint32_t>(terrainOctaves_), generated)) {
            TerrainComponent component;
            component.width = generated.width();
            component.depth = generated.depth();
            component.cellSize = generated.cellSize();
            component.origin = generated.origin();
            component.samples = generated.samples();
            pushUndo(scene);
            if (scene.setTerrain(selectedEntity_, component)) {
                sceneDirty_ = true;
                statusMessage_ = "Terreno procedural gerado e aplicado ao objeto.";
            } else {
                statusMessage_ = "O terreno foi gerado, mas a cena rejeitou os dados.";
            }
        } else {
            statusMessage_ = "Nao foi possivel gerar o terreno com esses parametros.";
        }
    }
    if (scene.terrain(selectedEntity_)) {
        if (ImGui::Button("Remover terreno", ImVec2(-1.0f, 0.0f))) {
            pushUndo(scene);
            if (scene.removeTerrain(selectedEntity_)) {
                sceneDirty_ = true;
                statusMessage_ = "Terreno removido do objeto.";
            }
        }
    }
    ImGui::TextDisabled("A origem e centralizada no objeto. A rotacao do terreno ainda nao e suportada pela fisica.");
    }

    if (ImGui::CollapsingHeader("Camera")) {
    ImGui::Separator();

    bool hasCamera = scene.camera(selectedEntity_) != nullptr;
    if (ImGui::Checkbox("Componente de camera", &hasCamera)) {
        if (hasCamera) {
            CameraComponent defaults{};
            bool hasPrimaryCamera = false;
            for (const EntityId id : scene.entities()) {
                const CameraComponent* other = scene.camera(id);
                if (other && other->primary) {
                    hasPrimaryCamera = true;
                    break;
                }
            }
            defaults.primary = !hasPrimaryCamera;
            pushUndo(scene);
            if (scene.setCamera(selectedEntity_, defaults)) {
                sceneDirty_ = true;
                statusMessage_ = "Componente de camera adicionado.";
            }
        } else {
            pushUndo(scene);
            scene.removeCamera(selectedEntity_);
            sceneDirty_ = true;
            statusMessage_ = "Componente de camera removido.";
        }
    }

    if (const CameraComponent* storedCamera = scene.camera(selectedEntity_)) {
        CameraComponent editedCamera = *storedCamera;
        const CameraComponent previousCamera = editedCamera;
        bool cameraChanged = false;
        bool cameraItemActivated = false;

        cameraChanged |= ImGui::DragFloat("Campo de visao (graus)",
            &editedCamera.verticalFovDegrees, 0.25f, 1.0f, 179.0f, "%.1f");
        cameraItemActivated |= ImGui::IsItemActivated();
        cameraChanged |= ImGui::DragFloat("Plano proximo",
            &editedCamera.nearPlane, 0.001f, 0.001f, 999999.0f, "%.3f");
        cameraItemActivated |= ImGui::IsItemActivated();
        editedCamera.nearPlane = glm::clamp(editedCamera.nearPlane, 0.001f, 999999.0f);
        cameraChanged |= ImGui::DragFloat("Plano distante",
            &editedCamera.farPlane, 1.0f, editedCamera.nearPlane + 0.001f,
            1000000.0f, "%.2f");
        cameraItemActivated |= ImGui::IsItemActivated();
        cameraChanged |= ImGui::Checkbox("Camera principal", &editedCamera.primary);
        cameraItemActivated |= ImGui::IsItemActivated();

        if (cameraChanged) {
            editedCamera.verticalFovDegrees =
                glm::clamp(editedCamera.verticalFovDegrees, 1.0f, 179.0f);
            editedCamera.farPlane = glm::clamp(editedCamera.farPlane,
                editedCamera.nearPlane + 0.001f, 1000000.0f);
            if (cameraItemActivated) pushUndo(scene, selectedEntity_, previousCamera);
            if (scene.setCamera(selectedEntity_, editedCamera)) {
                if (editedCamera.primary) {
                    for (const EntityId id : scene.entities()) {
                        if (id == selectedEntity_) continue;
                        const CameraComponent* other = scene.camera(id);
                        if (other && other->primary) {
                            CameraComponent nonPrimary = *other;
                            nonPrimary.primary = false;
                            scene.setCamera(id, nonPrimary);
                        }
                    }
                }
                sceneDirty_ = true;
                statusMessage_ = "Configuracoes de camera atualizadas.";
            } else {
                statusMessage_ = "Configuracao de camera invalida.";
            }
        }
        ImGui::TextDisabled("A rotacao do objeto define a orientacao da camera.");
        if (ImGui::Button("Remover camera")) {
            pushUndo(scene);
            scene.removeCamera(selectedEntity_);
            sceneDirty_ = true;
            statusMessage_ = "Componente de camera removido.";
        }
    }

    }

    if (ImGui::CollapsingHeader("Luz direcional")) {
    ImGui::Separator();

    bool hasDirectionalLight = scene.directionalLight(selectedEntity_) != nullptr;
    if (ImGui::Checkbox("Componente de luz direcional", &hasDirectionalLight)) {
        if (hasDirectionalLight) {
            pushUndo(scene);
            if (scene.setDirectionalLight(selectedEntity_, DirectionalLightComponent{})) {
                sceneDirty_ = true;
                statusMessage_ = "Luz direcional adicionada.";
            }
        } else {
            pushUndo(scene);
            scene.removeDirectionalLight(selectedEntity_);
            sceneDirty_ = true;
            statusMessage_ = "Luz direcional removida.";
        }
    }

    if (const DirectionalLightComponent* storedLight = scene.directionalLight(selectedEntity_)) {
        DirectionalLightComponent editedLight = *storedLight;
        const DirectionalLightComponent previousLight = editedLight;
        bool lightChanged = false;
        bool lightItemActivated = false;
        lightChanged |= ImGui::ColorEdit3("Cor da luz", glm::value_ptr(editedLight.color));
        lightItemActivated |= ImGui::IsItemActivated();
        lightChanged |= ImGui::SliderFloat("Intensidade da luz",
            &editedLight.intensity, 0.0f, 100.0f, "%.2f");
        lightItemActivated |= ImGui::IsItemActivated();

        if (lightChanged) {
            editedLight.color = glm::clamp(editedLight.color, glm::vec3(0.0f), glm::vec3(1.0f));
            editedLight.intensity = glm::clamp(editedLight.intensity, 0.0f, 100.0f);
            if (lightItemActivated) pushUndo(scene, selectedEntity_, previousLight);
            if (scene.setDirectionalLight(selectedEntity_, editedLight)) {
                sceneDirty_ = true;
                statusMessage_ = "Configuracoes da luz atualizadas.";
            }
        }
        ImGui::TextDisabled("A rotacao do objeto define a direcao da luz.");
        if (ImGui::Button("Remover luz direcional")) {
            pushUndo(scene);
            scene.removeDirectionalLight(selectedEntity_);
            sceneDirty_ = true;
            statusMessage_ = "Luz direcional removida.";
        }
    }

    }

    if (ImGui::CollapsingHeader("Interacao")) {
    ImGui::Separator();
    bool hasInteractable = scene.interactable(selectedEntity_) != nullptr;
    if (ImGui::Checkbox("Componente interativo", &hasInteractable)) {
        pushUndo(scene);
        if (hasInteractable) {
            if (scene.setInteractable(selectedEntity_, InteractableComponent{})) {
                sceneDirty_ = true;
                statusMessage_ = "Componente interativo adicionado.";
            }
        } else if (scene.removeInteractable(selectedEntity_)) {
            sceneDirty_ = true;
            statusMessage_ = "Componente interativo removido.";
        }
    }
    if (const InteractableComponent* storedInteractable = scene.interactable(selectedEntity_)) {
        InteractableComponent edited = *storedInteractable;
        const InteractableComponent previous = edited;
        bool changed = ImGui::Checkbox("Interacao habilitada", &edited.enabled);
        bool activated = ImGui::IsItemActivated();
        char promptBuffer[128]{};
        std::snprintf(promptBuffer, sizeof(promptBuffer), "%s", edited.prompt.c_str());
        changed |= ImGui::InputText("Prompt", promptBuffer, sizeof(promptBuffer));
        activated |= ImGui::IsItemActivated();
        edited.prompt = promptBuffer;
        changed |= ImGui::DragFloat("Distancia maxima", &edited.maxDistance,
                                    0.05f, 0.01f, 1000.0f, "%.2f");
        activated |= ImGui::IsItemActivated();
        edited.maxDistance = glm::clamp(edited.maxDistance, 0.01f, 1000.0f);
        if (changed) {
            if (activated) pushUndo(scene);
            if (scene.setInteractable(selectedEntity_, edited)) {
                sceneDirty_ = true;
                statusMessage_ = "Configuracao de interacao atualizada.";
            }
        }
        if (ImGui::Button("Remover componente interativo")) {
            pushUndo(scene);
            if (scene.removeInteractable(selectedEntity_)) {
                sceneDirty_ = true;
                statusMessage_ = "Componente interativo removido.";
            }
        }
    }

    }

    if (ImGui::CollapsingHeader("Malha")) {
    if (const MeshComponent* currentMesh = scene.mesh(selectedEntity_)) {
        bool meshVisible = currentMesh->visible;
        if (ImGui::Checkbox("Malha visivel", &meshVisible)) {
            pushUndo(scene);
            if (scene.setMeshVisible(selectedEntity_, meshVisible)) {
                sceneDirty_ = true;
                statusMessage_ = meshVisible ? "Malha exibida." : "Malha ocultada; entidade e scripts continuam ativos.";
            }
        }
    }

    }

    if (ImGui::CollapsingHeader("Fisica")) {
    ImGui::Separator();

    bool hasPhysicsBody = scene.physics(selectedEntity_) != nullptr;
    if (ImGui::Checkbox("Corpo fisico", &hasPhysicsBody)) {
        if (hasPhysicsBody) {
            PhysicsComponent defaults{};
            if (scene.setPhysics(selectedEntity_, defaults)) {
                physicsWorld_.removeBody(selectedEntity_);
                physicsWorld_.addBoxBody(selectedEntity_);
                sceneDirty_ = true;
                statusMessage_ = "Componente fisico adicionado a cena.";
            }
        } else {
            scene.removePhysics(selectedEntity_);
            physicsWorld_.removeBody(selectedEntity_);
            sceneDirty_ = true;
            statusMessage_ = "Componente fisico removido da cena.";
        }
    }

    if (const PhysicsComponent* stored = scene.physics(selectedEntity_)) {
        PhysicsComponent edited = *stored;
        bool changed = false;
        changed |= ImGui::Checkbox("Estatico", &edited.body.isStatic);
        bool rampEnabled = edited.isRamp;
        if (ImGui::Checkbox("Colisor de rampa", &rampEnabled)) {
            edited.isRamp = rampEnabled;
            if (rampEnabled) { edited.body.isStatic = true; edited.body.useGravity = false; }
            changed = true;
        }
        if (edited.isRamp) {
            edited.body.isStatic = true;
            edited.body.useGravity = false;
            int rampAxis = edited.rampRiseAxis == RampAxis::X ? 0 : 1;
            const char* axes[] = {"Subida no eixo X", "Subida no eixo Z"};
            if (ImGui::Combo("Direcao da rampa", &rampAxis, axes, 2)) {
                edited.rampRiseAxis = rampAxis == 0 ? RampAxis::X : RampAxis::Z;
                changed = true;
            }
            changed |= ImGui::Checkbox("Sobe no sentido positivo", &edited.rampRisesTowardPositive);
        }
        ImGui::BeginDisabled(edited.body.isStatic);
        changed |= ImGui::DragFloat("Massa", &edited.body.mass, 0.05f, 0.05f, 10000.0f, "%.2f");
        ImGui::EndDisabled();
        edited.body.mass = glm::clamp(edited.body.mass, 0.05f, 10000.0f);
        changed |= ImGui::SliderFloat("Restituicao", &edited.body.restitution, 0.0f, 1.0f, "%.2f");
        changed |= ImGui::Checkbox("Usar gravidade", &edited.body.useGravity);
        changed |= ImGui::DragFloat3("Velocidade", glm::value_ptr(edited.body.velocity), 0.05f, -1000.0f, 1000.0f, "%.2f");
        changed |= ImGui::DragFloat3("Colisor (meias dimensoes)", glm::value_ptr(edited.collider.halfExtents), 0.02f, 0.05f, 1000.0f, "%.2f");
        edited.collider.halfExtents = glm::clamp(edited.collider.halfExtents, glm::vec3(0.05f), glm::vec3(1000.0f));
        if (changed && scene.setPhysics(selectedEntity_, edited)) {
            sceneDirty_ = true;
            physicsWorld_.removeBody(selectedEntity_);
            if (edited.isRamp) {
                physicsWorld_.addRampBody(selectedEntity_,
                    RampCollider{edited.collider.halfExtents, edited.rampRiseAxis, edited.rampRisesTowardPositive},
                    RigidBody{edited.body.mass, edited.body.restitution, edited.body.velocity,
                              false, true});
            } else {
                physicsWorld_.addBoxBody(selectedEntity_,
                    BoxCollider{edited.collider.halfExtents},
                    RigidBody{edited.body.mass, edited.body.restitution, edited.body.velocity,
                              edited.body.useGravity, edited.body.isStatic});
            }
        }
    }

    ImGui::Separator();
    ImGui::Checkbox("Executar simulacao fisica", &physicsSimulationEnabled_);
    ImGui::TextDisabled(physicsSimulationEnabled_ ? "Simulacao em execucao" : "Simulacao pausada");
    ImGui::TextDisabled("Componentes fisicos salvos junto com a cena.");
    }

    if (ImGui::CollapsingHeader("Script Lua")) {
    ImGui::Separator();
    const ScriptComponent* currentScript = scene.script(selectedEntity_);
    if (!currentScript) {
        ImGui::TextDisabled("Este objeto ainda nao possui script.");
        ImGui::BeginDisabled(selectedScriptPath_.empty());
        if (ImGui::Button("Adicionar script selecionado", ImVec2(-1, 0))) {
            pushUndo(scene);
            if (scene.setScript(selectedEntity_, ScriptComponent{selectedScriptPath_, true})) {
                sceneDirty_ = true;
                statusMessage_ = "Script Lua adicionado ao objeto.";
            } else {
                statusMessage_ = "Nao foi possivel adicionar o script selecionado.";
            }
        }
        ImGui::EndDisabled();
    } else {
        ScriptComponent editedScript = *currentScript;
        ImGui::TextWrapped("Arquivo: %s", editedScript.assetPath.c_str());
        if (ImGui::Checkbox("Script habilitado", &editedScript.enabled)) {
            pushUndo(scene);
            if (scene.setScript(selectedEntity_, editedScript)) {
                sceneDirty_ = true;
                statusMessage_ = editedScript.enabled ? "Script habilitado." : "Script desabilitado.";
            }
        }
        if (!selectedScriptPath_.empty() && selectedScriptPath_ != editedScript.assetPath &&
            ImGui::Button("Trocar pelo script selecionado", ImVec2(-1, 0))) {
            pushUndo(scene);
            editedScript.assetPath = selectedScriptPath_;
            if (scene.setScript(selectedEntity_, editedScript)) {
                sceneDirty_ = true;
                statusMessage_ = "Script do objeto atualizado.";
            }
        }
        if (ImGui::Button("Remover script", ImVec2(-1, 0))) {
            pushUndo(scene);
            scene.removeScript(selectedEntity_);
            sceneDirty_ = true;
            statusMessage_ = "Script removido do objeto.";
        }
    }
    if (!selectedScriptPath_.empty()) {
        ImGui::TextWrapped("Script selecionado nos Assets: %s", selectedScriptPath_.c_str());
    }

    }

    if (ImGui::CollapsingHeader("Material")) {
    ImGui::Separator();
    const MaterialComponent* currentMaterial = scene.material(selectedEntity_);
    if (!currentMaterial) {
        ImGui::TextDisabled("Este objeto ainda nao possui material.");
        if (ImGui::Button("Adicionar material", ImVec2(-1, 0))) {
            pushUndo(scene);
            scene.setMaterial(selectedEntity_, MaterialComponent{});
            sceneDirty_ = true;
            statusMessage_ = "Material criado para o objeto.";
        }
    } else {
        MaterialComponent editedMaterial = *currentMaterial;
        bool materialChanged = false;
        ImGui::TextDisabled("Propriedades basicas do material");
        if (ImGui::Button("Copiar material")) {
            materialClipboard_ = editedMaterial;
            hasMaterialClipboard_ = true;
            statusMessage_ = "Material copiado para a area interna da AIGE.";
        }
        ImGui::SameLine();
        if (hasMaterialClipboard_ && ImGui::Button("Colar material")) {
            editedMaterial = materialClipboard_;
            materialChanged = true;
            pushUndo(scene);
        }
        if (ImGui::Button("Redefinir material")) {
            editedMaterial = MaterialComponent{};
            materialChanged = true;
            pushUndo(scene);
        }
        ImGui::Separator();
        ImGui::TextDisabled("Predefinicoes rapidas");
        const auto applyMaterialPreset = [&](const glm::vec3& color, float roughness, float metallic) {
            pushUndo(scene);
            editedMaterial.baseColor = color;
            editedMaterial.roughness = roughness;
            editedMaterial.metallic = metallic;
            materialChanged = true;
        };
        if (ImGui::Button("Metal", ImVec2(105, 0))) {
            applyMaterialPreset(glm::vec3(0.62f, 0.66f, 0.72f), 0.24f, 0.92f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Madeira", ImVec2(105, 0))) {
            applyMaterialPreset(glm::vec3(0.42f, 0.22f, 0.10f), 0.82f, 0.0f);
        }
        if (ImGui::Button("Plastico", ImVec2(105, 0))) {
            applyMaterialPreset(glm::vec3(0.12f, 0.32f, 0.78f), 0.28f, 0.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Pedra", ImVec2(105, 0))) {
            applyMaterialPreset(glm::vec3(0.48f, 0.49f, 0.50f), 0.94f, 0.0f);
        }
        ImGui::Separator();
        const bool colorChanged = ImGui::ColorEdit3("Cor base", glm::value_ptr(editedMaterial.baseColor));
        const bool colorActivated = ImGui::IsItemActivated();
        const bool roughnessChanged = ImGui::SliderFloat("Rugosidade", &editedMaterial.roughness, 0.04f, 1.0f, "%.2f");
        const bool roughnessActivated = ImGui::IsItemActivated();
        const bool metallicChanged = ImGui::SliderFloat("Metallicidade", &editedMaterial.metallic, 0.0f, 1.0f, "%.2f");
        const bool metallicActivated = ImGui::IsItemActivated();
        ImGui::Text("Textura: %s", editedMaterial.texturePath.empty() ? "Nenhuma" : editedMaterial.texturePath.c_str());
        if (!selectedTexturePath_.empty()) {
            ImGui::TextWrapped("Asset selecionado: %s", selectedTexturePath_.c_str());
            if (ImGui::Button("Aplicar textura selecionada", ImVec2(-1, 0))) {
                editedMaterial.texturePath = selectedTexturePath_;
                materialChanged = true;
                pushUndo(scene);
            }
        }
        if (!editedMaterial.texturePath.empty() &&
            ImGui::Button("Remover textura", ImVec2(-1, 0))) {
            editedMaterial.texturePath.clear();
            materialChanged = true;
            pushUndo(scene);
        }
        materialChanged = colorChanged || roughnessChanged || metallicChanged || materialChanged;
        if (colorActivated || roughnessActivated || metallicActivated) pushUndo(scene);
        if (materialChanged) {
            if (scene.setMaterial(selectedEntity_, editedMaterial)) {
                sceneDirty_ = true;
                statusMessage_ = "Propriedades do material atualizadas.";
            }
        }
        if (ImGui::Button("Remover material", ImVec2(-1, 0))) {
            pushUndo(scene);
            scene.removeMaterial(selectedEntity_);
            sceneDirty_ = true;
            statusMessage_ = "Material removido do objeto.";
        }
    }
    }

    ImGui::End();
}

void Editor::drawConsole() {
    ImGui::Begin("Console");
    ImGui::Text("%s", statusMessage_.c_str());
    ImGui::Text("Projeto: %s", hasProject_ ? currentProject_.name().c_str() : "Nenhum projeto aberto");
    ImGui::Text("Renderer: OpenGL 3.3 Core");
    ImGui::Text("Interface: Dear ImGui");
    ImGui::TextWrapped("Arquivo da cena: %s", currentScenePath_.empty() ? "Nenhuma cena salva" : currentScenePath_.c_str());
    if (sceneDirty_) ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.20f, 1.0f), "Alteracoes nao salvas (*)");
    ImGui::End();
}

void Editor::drawAiPanel() {
    if (!aiPanelOpen_) return;
    if (!ImGui::Begin("Criar com IA", &aiPanelOpen_)) { ImGui::End(); return; }
    ImGui::TextWrapped("Descreva o jogo. A AIGE envia o pedido ao Orquestrador local e apresenta um plano para aprovacao.");
    ImGui::TextDisabled("A IA analisa codigo C/C++, scripts Lua, cenas e metadados de assets dentro de limites de seguranca.");
    if (!hasProject_) {
        ImGui::TextDisabled("Abra ou crie um projeto antes de usar a IA.");
    } else {
        ImGui::Text("Projeto: %s", currentProject_.name().c_str());
        ImGui::Combo("Provedor", &aiProvider_, "OpenAI\0Ollama local\0Gemini\0Mock (teste)\0");
        ImGui::TextDisabled("Escreva o pedido completo. O campo aceita varias linhas; use Enter para separar instrucoes.");
        ImGui::InputTextMultiline("##ai_instruction", aiInstruction_, sizeof(aiInstruction_),
            ImVec2(-1.0f, 220.0f), ImGuiInputTextFlags_AllowTabInput);

        if (aiJob_.valid() && aiJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            std::string result = aiJob_.get();
            if (aiJobKind_ == 1) {
                std::string id = readJsonString(result, "task_id");
                if (!id.empty()) {
                    aiTaskId_ = id;
                    aiPlanPreview_ = result;
                    aiPlanApproved_ = false;
                    aiNextBatchReady_ = false;
                    aiJobStatus_ = "Plano gerado. Revise antes de aprovar.";
                } else aiJobStatus_ = result;
            } else if (aiJobKind_ == 2) {
                if (result == "APPROVED") {
                    aiPlanApproved_ = true;
                    aiNextBatchReady_ = false;
                    aiJobStatus_ = "Plano aprovado. Aguardando a AIGE aplicar na cena...";
                    const std::string taskId = aiTaskId_;
                    aiJobKind_ = 3;
                    aiJob_ = std::async(std::launch::async, [taskId]() {
                        return pollOrchestratorTask(taskId);
                    });
                } else {
                    aiJobStatus_ = result;
                    aiPlanApproved_ = false;
                }
            } else if (aiJobKind_ == 3 || aiJobKind_ == 8) {
                if (result == "APPLIED") {
                    aiNextBatchReady_ = false;
                    aiJobStatus_ = "Concluido! A IA aplicou as acoes na cena.";
                    aiPlanPreview_.clear();
                    aiTaskId_.clear();
                    aiPlanApproved_ = false;
                } else if (result.rfind("BATCH_READY:", 0) == 0) {
                    aiNextBatchReady_ = true;
                    std::string progress = result.substr(12);
                    std::replace(progress.begin(), progress.end(), ':', '/');
                    aiJobStatus_ = "Lote " + progress + " concluido. Aprove o proximo lote para continuar.";
                } else if (result == "TIMEOUT") {
                    aiNextBatchReady_ = false;
                    aiJobStatus_ = "Plano aprovado. O editor ainda nao confirmou a aplicacao. Clique em Verificar aplicacao.";
                } else {
                    aiNextBatchReady_ = false;
                    aiJobStatus_ = result;
                }
            } else if (aiJobKind_ == 4) {
                const std::string repairProposal = readJsonValue(result, "proposal");
                aiRepairId_ = readJsonString(repairProposal, "repair_id");
                aiRepairPreview_ = formatRepairCheck(result);
                aiRepairApproved_ = false;
                if (!aiRepairId_.empty()) {
                    aiRepairStatus_ = "Falha encontrada. A IA preparou uma proposta; revise antes de aprovar.";
                } else if (result.find("\"status\": \"passed\"") != std::string::npos ||
                           result.find("\"status\":\"passed\"") != std::string::npos) {
                    aiRepairStatus_ = "Testes aprovados. Nenhuma correção necessária.";
                } else {
                    aiRepairStatus_ = "Resultado dos testes recebido. Consulte os detalhes abaixo.";
                }
            } else if (aiJobKind_ == 6) {
                aiRepairHistoryPreview_ = result;
                aiRepairStatus_ = result.rfind("Orquestrador HTTP", 0) == 0
                    ? "Nao foi possivel carregar o historico: " + result
                    : "Historico de correcoes atualizado.";
            } else if (aiJobKind_ == 7) {
                aiProjectCheckPreview_ = result;
                aiProjectCheckFailed_ = readJsonString(result, "test_status") == "failed";
                aiRepairStatus_ = result.rfind("Orquestrador HTTP", 0) == 0
                    ? "Falha ao analisar projeto e executar testes: " + result
                    : (aiProjectCheckFailed_
                        ? "Os testes falharam. Voce pode solicitar uma proposta de correcao para revisar."
                        : "Analise do projeto e testes concluida. Consulte o resultado abaixo.");
            } else if (aiJobKind_ == 5) {
                aiRepairPreview_ = formatRepairCheck(result);
                if (result.rfind("APPROVAL_FAILED:", 0) == 0) {
                    aiRepairApproved_ = false;
                    aiRepairStatus_ = result.substr(16);
                } else if (result.rfind("RETEST_FAILED:", 0) == 0) {
                    aiRepairApproved_ = true;
                    aiRepairStatus_ = "Correção aplicada, mas não foi possível concluir o reteste: " + result.substr(14);
                } else {
                    const std::string nextProposal = readJsonValue(result, "next_proposal");
                    const std::string nextRepairId = readJsonString(nextProposal, "repair_id");
                    const std::string repairStatus = readJsonString(result, "status");
                    if (!nextRepairId.empty()) {
                        aiRepairId_ = nextRepairId;
                        aiRepairApproved_ = false;
                        aiRepairStatus_ = "Os testes ainda falharam. A IA preparou a próxima proposta; revise antes de aprovar.";
                    } else {
                        aiRepairApproved_ = true;
                        if (repairStatus == "validated") {
                            aiRepairStatus_ = "Correção aplicada e testes aprovados!";
                        } else if (readJsonString(nextProposal, "status") == "no_safe_patch") {
                            aiRepairStatus_ = "Os testes ainda falharam, mas a IA não encontrou uma correção segura. É necessária análise manual.";
                        } else {
                            const std::string iteration = readJsonValue(result, "iteration");
                            const std::string maxIterations = readJsonValue(result, "max_iterations");
                            const std::string proposalStatus = readJsonString(nextProposal, "status");
                            if (!iteration.empty() && iteration == maxIterations) {
                                aiRepairStatus_ = "Limite de " + maxIterations + " tentativas atingido. A correcao precisa de revisao manual.";
                            } else if (proposalStatus == "unavailable") {
                                aiRepairStatus_ = "Os testes ainda falharam, mas a IA nao conseguiu preparar outra proposta. Revise manualmente.";
                            } else {
                                aiRepairStatus_ = "Correção aplicada, mas os testes ainda falharam. Revise o resultado.";
                            }
                        }
                    }
                }
            }
            if (aiJobKind_ != 3 || !aiJob_.valid()) aiJobKind_ = 0;
        }

        ImGui::BeginDisabled(playModeEnabled_ || aiJob_.valid() || aiInstruction_[0] == '\0');
        if (ImGui::Button("Gerar plano com IA", ImVec2(-1.0f, 0.0f))) {
            const std::string project = currentProject_.name();
            const std::string projectRoot = currentProject_.rootPath().string();
            const std::string instruction = aiInstruction_;
            const std::string provider = aiProvider_ == 0 ? "openai" : (aiProvider_ == 1 ? "ollama" : (aiProvider_ == 2 ? "gemini" : "mock"));
            aiJobStatus_ = "Gerando plano em segundo plano...";
            aiPlanPreview_.clear(); aiTaskId_.clear(); aiPlanApproved_ = false; aiJobKind_ = 1;
            aiJob_ = std::async(std::launch::async, [project, projectRoot, instruction, provider]() {
                std::string response, error;
                std::string body = "{\"project\":\"" + escapeJson(project) +
                    "\",\"project_root\":\"" + escapeJson(projectRoot) +
                    "\",\"instruction\":\"" + escapeJson(instruction) + "\"}";
                if (!postOrchestrator(L"/api/tasks", body, response, error)) return error;
                std::string taskId = readJsonString(response, "task_id");
                if (taskId.empty()) return std::string("Resposta invalida ao criar tarefa: ") + response.substr(0, 300);
                response.clear();
                std::wstring endpoint = L"/api/tasks/" + std::wstring(taskId.begin(), taskId.end()) + L"/generate-plan";
                if (!postOrchestrator(endpoint, "{\"provider\":\"" + provider + "\"}", response, error)) return error;
                return response;
            });
        }
        ImGui::EndDisabled();

        if (aiJob_.valid()) ImGui::TextDisabled("Aguardando resposta do Orquestrador...");
        if (!aiJobStatus_.empty()) ImGui::TextWrapped("%s", aiJobStatus_.c_str());
        if (!aiPlanPreview_.empty()) {
            ImGui::Separator();
            ImGui::Text("Proposta da IA (nao aplicada):");
            ImGui::BeginChild("AIPlanPreview", ImVec2(0, 120), true);
            ImGui::TextWrapped("%s", aiPlanPreview_.c_str());
            ImGui::EndChild();
            const std::string constructionReport = formatConstructionReport(aiPlanPreview_);
            if (!constructionReport.empty()) {
                ImGui::Separator();
                ImGui::Text("RELATORIO DE QUALIDADE DA CONSTRUCAO");
                ImGui::BeginChild("AIConstructionReport", ImVec2(0, 125), true);
                ImGui::TextWrapped("%s", constructionReport.c_str());
                ImGui::EndChild();
            }
            const std::string spatialPreview = formatSpatialWarnings(aiPlanPreview_);
            if (!spatialPreview.empty()) {
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.20f, 1.0f), "VALIDACAO ESPACIAL DA CONSTRUCAO");
                ImGui::BeginChild("AISpatialWarnings", ImVec2(0, 105), true);
                ImGui::TextWrapped("%s", spatialPreview.c_str());
                ImGui::EndChild();
            }
            if (!aiPlanApproved_) {
                ImGui::BeginDisabled(playModeEnabled_ || aiJob_.valid() || aiTaskId_.empty());
                if (ImGui::Button("Aprovar e aplicar na cena", ImVec2(-1.0f, 0.0f))) {
                    const std::string taskId = aiTaskId_;
                    aiJobKind_ = 2;
                    aiJobStatus_ = "Enviando aprovacao...";
                    aiJob_ = std::async(std::launch::async, [taskId]() {
                        std::string response, error;
                        const std::wstring endpoint = L"/api/tasks/" +
                            std::wstring(taskId.begin(), taskId.end()) + L"/approve";
                        if (!postOrchestrator(endpoint, "{\"confirm\":true}", response, error)) return error;
                        return std::string("APPROVED");
                    });
                }
                ImGui::EndDisabled();
            } else {
                if (aiNextBatchReady_) {
                    ImGui::BeginDisabled(playModeEnabled_ || aiJob_.valid() || aiTaskId_.empty());
                    if (ImGui::Button("Aprovar proximo lote", ImVec2(-1.0f, 0.0f))) {
                        const std::string taskId = aiTaskId_;
                        aiNextBatchReady_ = false;
                        aiJobKind_ = 8;
                        aiJobStatus_ = "Aprovando o proximo lote e aguardando a aplicacao...";
                        aiJob_ = std::async(std::launch::async, [taskId]() {
                            std::string response, error;
                            const std::wstring endpoint = L"/api/tasks/" +
                                std::wstring(taskId.begin(), taskId.end()) + L"/approve-next-batch";
                            if (!postOrchestrator(endpoint, "{\"confirm\":true}", response, error)) return error;
                            return pollOrchestratorTask(taskId);
                        });
                    }
                    ImGui::EndDisabled();
                }
                ImGui::BeginDisabled(playModeEnabled_ || aiJob_.valid() || aiTaskId_.empty());
                if (ImGui::Button("Verificar aplicacao", ImVec2(-1.0f, 0.0f))) {
                    const std::string taskId = aiTaskId_;
                    aiJobKind_ = 3;
                    aiJobStatus_ = "Verificando se a cena foi atualizada...";
                    aiJob_ = std::async(std::launch::async, [taskId]() {
                        return pollOrchestratorTask(taskId);
                    });
                }
                ImGui::EndDisabled();
            }
        }
        if (playModeEnabled_) ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.20f, 1.0f), "Pare o jogo antes de gerar ou aprovar.");
    }
    ImGui::Separator();
    ImGui::Text("TESTES E CORRECOES DE CODIGO");
    ImGui::TextWrapped("Compile a engine, execute os testes automatizados e, se houver falha, prepare uma proposta limitada de correcao em C/C++.");
    ImGui::BeginDisabled(playModeEnabled_ || aiJob_.valid());
    if (ImGui::Button("Compilar, testar e analisar falhas", ImVec2(-1.0f, 0.0f))) {
        aiRepairId_.clear();
        aiRepairPreview_.clear();
        aiRepairApproved_ = false;
        aiRepairStatus_ = "Compilando a engine, executando testes e analisando o resultado...";
        aiJobKind_ = 4;
        const std::string projectRoot = currentProject_.rootPath().string();
        aiJob_ = std::async(std::launch::async, [projectRoot]() {
            std::string response, error;
            const std::string body = "{\"suite\":\"all\",\"project_root\":\"" + escapeJson(projectRoot) + "\"}";
            if (!postOrchestrator(L"/api/repairs/build-check", body, response, error)) return error;
            return response;
        });
    }
    if (ImGui::Button("Analisar projeto + testar engine", ImVec2(-1.0f, 0.0f))) {
        const std::string projectRoot = currentProject_.rootPath().string();
        aiProjectCheckPreview_.clear();
        aiRepairStatus_ = "Analisando os arquivos do projeto e executando os testes da engine...";
        aiJobKind_ = 7;
        aiJob_ = std::async(std::launch::async, [projectRoot]() {
            std::string response, error;
            const std::wstring endpoint = L"/api/projects/current/check";
            const std::string body = "{\"suite\":\"all\",\"project_root\":\"" + escapeJson(projectRoot) +
                "\",\"question\":\"Analise o projeto e verifique os testes automatizados da engine.\"}";
            if (!postOrchestrator(endpoint, body, response, error)) return error;
            return response;
        });
    }
    ImGui::EndDisabled();
    if (aiProjectCheckFailed_) {
        ImGui::BeginDisabled(playModeEnabled_ || aiJob_.valid());
        if (ImGui::Button("Preparar proposta de correcao com IA", ImVec2(-1.0f, 0.0f))) {
            aiRepairId_.clear();
            aiRepairPreview_.clear();
            aiRepairApproved_ = false;
            aiRepairStatus_ = "Preparando proposta limitada; nenhum arquivo sera alterado ainda...";
            aiJobKind_ = 4;
            const std::string projectRoot = currentProject_.rootPath().string();
            aiJob_ = std::async(std::launch::async, [projectRoot]() {
                std::string response, error;
                const std::string body = "{\"suite\":\"all\",\"project_root\":\"" + escapeJson(projectRoot) + "\"}";
                if (!postOrchestrator(L"/api/repairs/build-check", body, response, error)) return error;
                return response;
            });
        }
        ImGui::EndDisabled();
    }
    if (!aiProjectCheckPreview_.empty()) {
        ImGui::Text("Resultado da analise combinada:");
        ImGui::BeginChild("AIProjectCheckPreview", ImVec2(0, 160), true);
        const std::string readableProjectCheck = formatProjectCheck(aiProjectCheckPreview_);
        ImGui::TextWrapped("%s", readableProjectCheck.c_str());
        ImGui::EndChild();
    }
    ImGui::BeginDisabled(aiJob_.valid());
    if (ImGui::Button("Atualizar historico de correcoes", ImVec2(-1.0f, 0.0f))) {
        aiRepairHistoryPreview_.clear();
        aiRepairStatus_ = "Carregando historico de correcoes...";
        aiJobKind_ = 6;
        aiJob_ = std::async(std::launch::async, []() {
            std::string response, error;
            if (!postOrchestrator(L"/api/repairs/history?limit=20", "", response, error, L"GET")) return error;
            return response;
        });
    }
    ImGui::EndDisabled();
    if (!aiRepairStatus_.empty()) ImGui::TextWrapped("%s", aiRepairStatus_.c_str());
    if (!aiRepairHistoryPreview_.empty()) {
        ImGui::Text("Historico recente (metadados):");
        ImGui::BeginChild("AIRepairHistory", ImVec2(0, 180), true);
        const std::string historyText = formatRepairHistory(aiRepairHistoryPreview_);
        ImGui::TextWrapped("%s", historyText.c_str());
        ImGui::EndChild();
    }
    if (!aiRepairPreview_.empty()) {
        ImGui::BeginChild("AIRepairPreview", ImVec2(0, 135), true);
        ImGui::TextWrapped("%s", aiRepairPreview_.c_str());
        ImGui::EndChild();
    }
    if (!aiRepairId_.empty() && !aiRepairApproved_) {
        ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.20f, 1.0f), "A proposta ainda NAO alterou nenhum arquivo.");
        ImGui::BeginDisabled(playModeEnabled_ || aiJob_.valid());
        if (ImGui::Button("Aprovar correcao e retestar", ImVec2(-1.0f, 0.0f))) {
            const std::string repairId = aiRepairId_;
            aiRepairStatus_ = "Aplicando a correcao aprovada e executando os testes novamente...";
            aiJobKind_ = 5;
            aiJob_ = std::async(std::launch::async, [repairId]() {
                std::string response, error;
                const std::wstring base = L"/api/repairs/" + std::wstring(repairId.begin(), repairId.end());
                if (!postOrchestrator(base + L"/approve", "{\"confirm\":true}", response, error)) return std::string("APPROVAL_FAILED:") + error;
                response.clear();
                if (!postOrchestrator(base + L"/retest", "", response, error)) return std::string("RETEST_FAILED:") + error;
                return response;
            });
        }
        ImGui::EndDisabled();
    }
    if (playModeEnabled_) ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.20f, 1.0f), "Pare o jogo antes de executar ou aprovar correcoes.");
    ImGui::Separator();
    ImGui::TextWrapped("A IA apenas propoe acoes permitidas. Nada e aplicado sem aprovacao explicita.");
    ImGui::End();
}

void Editor::drawAssetsPanel(Scene& scene) {
    ImGui::Begin("Recursos###Assets");

    if (!hasProject_) {
        ImGui::TextDisabled("Abra ou crie um projeto para visualizar seus assets.");
        ImGui::End();
        return;
    }

    if (ImGui::Button("Importar asset")) requestImportAssetDialog();
    ImGui::SameLine();
    if (ImGui::Button("Abrir pasta")) {
        const std::string directory = currentProject_.assetsPath().generic_string();
        std::string fileUrl = "file:///";
        constexpr char hex[] = "0123456789ABCDEF";
        for (unsigned char ch : directory) {
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                (ch >= '0' && ch <= '9') || ch == '/' || ch == ':' ||
                ch == '-' || ch == '_' || ch == '.' || ch == '~') {
                fileUrl.push_back(static_cast<char>(ch));
            } else {
                fileUrl.push_back('%');
                fileUrl.push_back(hex[ch >> 4]);
                fileUrl.push_back(hex[ch & 0x0F]);
            }
        }
        if (!SDL_OpenURL(fileUrl.c_str())) {
            statusMessage_ = "Nao foi possivel abrir a pasta Assets: " + std::string(SDL_GetError());
        } else {
            statusMessage_ = "Pasta Assets aberta no explorador do sistema.";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Atualizar lista  (F5)")) assetsRefreshRequested_ = true;
    ImGui::SameLine();
    ImGui::TextDisabled("%zu arquivo(s)", assetEntries_.size());

    if (assetsRefreshRequested_) {
        std::string scanError;
        if (AssetRegistry::scan(currentProject_.assetsPath(), assetEntries_, &scanError)) {
            assetsRefreshRequested_ = false;
            if (!selectedScriptPath_.empty()) {
                const bool scriptStillValid = std::any_of(
                    assetEntries_.begin(), assetEntries_.end(),
                    [this](const AssetEntry& asset) {
                        return asset.type == AssetType::Script &&
                            asset.relativePath.extension() == ".lua" &&
                            asset.relativePath.generic_string() == selectedScriptPath_;
                    }
                );
                if (!scriptStillValid) {
                    selectedScriptPath_.clear();
                    statusMessage_ = "Selecao removida: o script Lua nao esta mais disponivel.";
                }
            }
            if (!selectedTexturePath_.empty()) {
                const bool textureStillValid = std::any_of(
                    assetEntries_.begin(), assetEntries_.end(),
                    [this](const AssetEntry& asset) {
                        return asset.type == AssetType::Texture &&
                            asset.relativePath.generic_string() == selectedTexturePath_;
                    }
                );
                if (!textureStillValid) {
                    selectedTexturePath_.clear();
                    statusMessage_ = "Selecao removida: a textura nao esta mais disponivel.";
                }
            }
            if (!selectedAssetPath_.empty()) {
                const bool selectionStillValid = std::any_of(
                    assetEntries_.begin(), assetEntries_.end(),
                    [this](const AssetEntry& asset) {
                        return asset.type == AssetType::Model &&
                            asset.extension == ".obj" &&
                            asset.relativePath.generic_string() == selectedAssetPath_;
                    }
                );
                if (!selectionStillValid) {
                    selectedAssetPath_.clear();
                    statusMessage_ = "Selecao removida: o modelo nao esta mais disponivel.";
                }
            }
        } else {
            statusMessage_ = "Falha ao atualizar Assets: " + scanError;
            assetsRefreshRequested_ = false;
        }
    }

    ImGui::Separator();
    if (selectedEntity_ != InvalidEntity && scene.exists(selectedEntity_)) {
        const NameComponent* selectedName = scene.name(selectedEntity_);
        ImGui::Text("Objeto selecionado: %s", selectedName ? selectedName->value.c_str() : "Entidade");
        if (ImGui::Button("Aplicar modelo ao objeto") && !selectedAssetPath_.empty()) {
            pushUndo(scene);
            if (scene.setMesh(selectedEntity_, selectedAssetPath_)) {
                sceneDirty_ = true;
                statusMessage_ = "Modelo aplicado: " + selectedAssetPath_;
            } else {
                statusMessage_ = "Nao foi possivel atribuir o modelo selecionado.";
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Remover modelo")) {
            pushUndo(scene);
            if (scene.setMesh(selectedEntity_, "")) {
                sceneDirty_ = true;
                statusMessage_ = "Modelo removido do objeto.";
                selectedAssetPath_.clear();
            }
        }
        if (selectedAssetPath_.empty()) ImGui::TextDisabled("Selecione um modelo OBJ na lista.");
    } else {
        ImGui::TextDisabled("Selecione um objeto na Hierarquia para atribuir um modelo.");
    }

    ImGui::Separator();
    if (assetFilter_[0] != '\\0') {
        ImGui::SetNextItemWidth(-90.0f);
    } else {
        ImGui::SetNextItemWidth(-1.0f);
    }
    ImGui::InputTextWithHint("##assetFilter", "Pesquisar assets por nome, tipo ou caminho...",
                             assetFilter_, sizeof(assetFilter_));
    if (assetFilter_[0] != '\\0') {
        ImGui::SameLine();
        if (ImGui::Button("Limpar")) assetFilter_[0] = '\\0';
    }

    std::string filter = assetFilter_;
    std::transform(filter.begin(), filter.end(), filter.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

    auto assetTypeLabel = [](AssetType type) -> const char* {
        switch (type) {
            case AssetType::Model: return "Modelo";
            case AssetType::Texture: return "Textura";
            case AssetType::Audio: return "Audio";
            case AssetType::Material: return "Material";
            case AssetType::Script: return "Script";
            case AssetType::Unknown: break;
        }
        return "Desconhecido";
    };

    const auto assetFormatLabel = [&assetTypeLabel](const AssetEntry& asset) -> const char* {
        switch (asset.type) {
            case AssetType::Model:
                return asset.extension == ".obj" ? "Modelo OBJ" : "Modelo (suporte pendente)";
            case AssetType::Texture:
                return asset.extension == ".hdr" ? "Textura HDR (nao suportada)" : "Textura";
            case AssetType::Audio: return "Audio (reproducao pendente)";
            case AssetType::Material: return "Material (suporte pendente)";
            case AssetType::Script: return "Script Lua";
            case AssetType::Unknown: break;
        }
        return assetTypeLabel(asset.type);
    };

    static const char* assetTypeFilters[] = {
        "Todos os tipos", "Modelos", "Texturas", "Audios", "Materiais", "Scripts", "Desconhecidos"
    };
    const float typeFilterWidth = std::min(220.0f, ImGui::GetContentRegionAvail().x);
    ImGui::SetNextItemWidth(std::max(1.0f, typeFilterWidth));
    ImGui::Combo("Filtrar por tipo", &assetTypeFilter_, assetTypeFilters,
                 IM_ARRAYSIZE(assetTypeFilters));

    std::vector<const AssetEntry*> visibleAssets;
    for (const AssetEntry& asset : assetEntries_) {
        const std::string relative = asset.relativePath.generic_string();
        const std::string filename = asset.relativePath.filename().string();
        std::string searchable = filename + " " + relative + " " + assetFormatLabel(asset);
        std::transform(searchable.begin(), searchable.end(), searchable.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        const bool matchesText = filter.empty() || searchable.find(filter) != std::string::npos;
        const bool matchesType = assetTypeFilter_ == 0 ||
            static_cast<int>(asset.type) + 1 == assetTypeFilter_;
        if (matchesText && matchesType) {
            visibleAssets.push_back(&asset);
        }
    }

    ImGui::TextDisabled("%zu de %zu asset(s)", visibleAssets.size(), assetEntries_.size());
    const auto countAssetsOfType = [this](AssetType type) {
        return static_cast<std::size_t>(std::count_if(
            assetEntries_.begin(), assetEntries_.end(),
            [type](const AssetEntry& asset) { return asset.type == type; }));
    };
    ImGui::TextDisabled("%zu modelos  |  %zu texturas  |  %zu scripts  |  %zu audios",
        countAssetsOfType(AssetType::Model),
        countAssetsOfType(AssetType::Texture),
        countAssetsOfType(AssetType::Script),
        countAssetsOfType(AssetType::Audio));
    ImGui::TextWrapped("Importacao organizada por categoria. O renderizador usa modelos OBJ e texturas PNG/JPG/TGA/BMP; outros formatos podem ficar armazenados, mas ainda nao sao aplicaveis.");
    if (assetEntries_.empty()) {
        ImGui::TextDisabled("Nenhum asset suportado encontrado.");
    } else if (visibleAssets.empty()) {
        ImGui::TextDisabled("Nenhum asset corresponde a pesquisa.");
    } else if (ImGui::BeginTable("AssetList", 4,
               ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
               ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY |
               ImGuiTableFlags_Sortable, ImVec2(0, 0))) {
        ImGui::TableSetupColumn("Nome");
        ImGui::TableSetupColumn("Tipo", ImGuiTableColumnFlags_WidthFixed, 100.0f);
        ImGui::TableSetupColumn("Caminho");
        ImGui::TableSetupColumn("Tamanho", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort, 100.0f);
        ImGui::TableHeadersRow();

        if (ImGuiTableSortSpecs* sortSpecs = ImGui::TableGetSortSpecs()) {
            if (sortSpecs->SpecsCount > 0) {
                const ImGuiTableColumnSortSpecs sortSpec = sortSpecs->Specs[0];
                std::sort(visibleAssets.begin(), visibleAssets.end(),
                          [sortSpec, &assetTypeLabel, &assetFormatLabel](const AssetEntry* lhs, const AssetEntry* rhs) {
                    std::string left;
                    std::string right;
                    switch (sortSpec.ColumnIndex) {
                        case 0:
                            left = lhs->relativePath.filename().string();
                            right = rhs->relativePath.filename().string();
                            break;
                        case 1:
                            left = assetFormatLabel(*lhs);
                            right = assetFormatLabel(*rhs);
                            break;
                        default:
                            left = lhs->relativePath.generic_string();
                            right = rhs->relativePath.generic_string();
                            break;
                    }
                    std::transform(left.begin(), left.end(), left.begin(),
                                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                    std::transform(right.begin(), right.end(), right.begin(),
                                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                    return sortSpec.SortDirection == ImGuiSortDirection_Descending
                        ? left > right : left < right;
                });
                sortSpecs->SpecsDirty = false;
            }
        }

        for (const AssetEntry* assetEntry : visibleAssets) {
            const AssetEntry& asset = *assetEntry;
            const std::string relative = asset.relativePath.generic_string();
            const std::string filename = asset.relativePath.filename().string();
            const char* type = assetFormatLabel(asset);

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const bool isSelectableModel = asset.type == AssetType::Model &&
                asset.extension == ".obj";
            const bool isSelectableTexture = asset.type == AssetType::Texture;
            const bool isSelectableScript = asset.type == AssetType::Script &&
                asset.relativePath.extension() == ".lua";
            if (isSelectableModel || isSelectableTexture || isSelectableScript) {
                const bool selected = isSelectableModel
                    ? selectedAssetPath_ == relative
                    : isSelectableTexture ? selectedTexturePath_ == relative
                    : selectedScriptPath_ == relative;
                const std::string selectableLabel = filename + "##asset_" + relative;
                if (ImGui::Selectable(selectableLabel.c_str(), selected,
                                      ImGuiSelectableFlags_SpanAllColumns)) {
                    if (isSelectableModel) selectedAssetPath_ = relative;
                    if (isSelectableTexture) selectedTexturePath_ = relative;
                    if (isSelectableScript) selectedScriptPath_ = relative;
                }
            } else {
                ImGui::TextUnformatted(filename.c_str());
            }
            if (ImGui::BeginPopupContextItem(("AssetContext_" + relative).c_str())) {
                if (ImGui::MenuItem("Copiar caminho completo")) {
                    const std::string absolutePath = (currentProject_.assetsPath() / asset.relativePath).string();
                    ImGui::SetClipboardText(absolutePath.c_str());
                    statusMessage_ = "Caminho completo do asset copiado para a area de transferencia.";
                }
                if (ImGui::MenuItem("Copiar caminho relativo")) {
                    const std::string relativePath = asset.relativePath.generic_string();
                    ImGui::SetClipboardText(relativePath.c_str());
                    statusMessage_ = "Caminho relativo do asset copiado para a area de transferencia.";
                }
                if (isSelectableModel) {
                    if (ImGui::MenuItem("Selecionar modelo")) selectedAssetPath_ = relative;
                    if (ImGui::MenuItem("Mostrar detalhes")) {
                        selectedAssetPath_ = relative;
                        statusMessage_ = "Modelo selecionado: " + relative;
                    }
                }
                if (isSelectableTexture) {
                    if (ImGui::MenuItem("Selecionar textura")) selectedTexturePath_ = relative;
                    if (ImGui::MenuItem("Mostrar detalhes")) {
                        selectedTexturePath_ = relative;
                        statusMessage_ = "Textura selecionada: " + relative;
                    }
                }
                if (isSelectableScript) {
                    if (ImGui::MenuItem("Selecionar script Lua")) selectedScriptPath_ = relative;
                    if (ImGui::MenuItem("Mostrar detalhes")) {
                        selectedScriptPath_ = relative;
                        statusMessage_ = "Script Lua selecionado: " + relative;
                    }
                }
                if (ImGui::MenuItem("Abrir local do arquivo")) {
                    const std::filesystem::path assetPath = currentProject_.assetsPath() / asset.relativePath;
                    const std::string directory = assetPath.parent_path().generic_string();
                    std::string fileUrl = "file:///";
                    constexpr char hex[] = "0123456789ABCDEF";
                    for (unsigned char ch : directory) {
                        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                            (ch >= '0' && ch <= '9') || ch == '/' || ch == ':' ||
                            ch == '-' || ch == '_' || ch == '.' || ch == '~') {
                            fileUrl.push_back(static_cast<char>(ch));
                        } else {
                            fileUrl.push_back('%');
                            fileUrl.push_back(hex[ch >> 4]);
                            fileUrl.push_back(hex[ch & 0x0F]);
                        }
                    }
                    if (!SDL_OpenURL(fileUrl.c_str())) {
                        statusMessage_ = "Nao foi possivel abrir o local do asset: " + std::string(SDL_GetError());
                    } else {
                        statusMessage_ = "Pasta do asset aberta no explorador do sistema.";
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(type);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(relative.c_str());
            ImGui::TableNextColumn();
            std::error_code sizeError;
            const std::uintmax_t fileSize = std::filesystem::file_size(
                currentProject_.assetsPath() / asset.relativePath, sizeError);
            if (sizeError) {
                ImGui::TextDisabled("Indisponivel");
            } else if (fileSize >= 1024ull * 1024ull) {
                ImGui::Text("%.2f MB", static_cast<double>(fileSize) / (1024.0 * 1024.0));
            } else if (fileSize >= 1024ull) {
                ImGui::Text("%.2f KB", static_cast<double>(fileSize) / 1024.0);
            } else {
                ImGui::Text("%llu B", static_cast<unsigned long long>(fileSize));
            }
        }
        ImGui::EndTable();
    }

    if (!selectedTexturePath_.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("Textura selecionada: %s", selectedTexturePath_.c_str());
        if (ImGui::SmallButton("Limpar textura selecionada")) selectedTexturePath_.clear();
    }
    if (!selectedScriptPath_.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("Script Lua selecionado: %s", selectedScriptPath_.c_str());
        if (ImGui::SmallButton("Limpar script selecionado")) selectedScriptPath_.clear();
    }

    if (!selectedAssetPath_.empty()) {
        ImGui::Separator();
        ImGui::Text("Modelo selecionado");
        ImGui::SameLine();
        if (ImGui::SmallButton("Limpar selecao")) selectedAssetPath_.clear();
    }

    if (!selectedAssetPath_.empty()) {
        const std::filesystem::path selectedPath = currentProject_.assetsPath() / selectedAssetPath_;
        std::error_code fileError;
        const std::uintmax_t fileSize = std::filesystem::file_size(selectedPath, fileError);

        ImGui::Separator();
        ImGui::Text("Detalhes do modelo selecionado");
        ImGui::TextWrapped("Caminho: %s", selectedAssetPath_.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Copiar caminho")) {
            const std::string absolutePath = selectedPath.string();
            ImGui::SetClipboardText(absolutePath.c_str());
            statusMessage_ = "Caminho do modelo copiado para a area de transferencia.";
        }
        if (!fileError) {
            if (fileSize >= 1024ull * 1024ull) {
                ImGui::Text("Tamanho: %.2f MB", static_cast<double>(fileSize) / (1024.0 * 1024.0));
            } else if (fileSize >= 1024ull) {
                ImGui::Text("Tamanho: %.2f KB", static_cast<double>(fileSize) / 1024.0);
            } else {
                ImGui::Text("Tamanho: %llu bytes", static_cast<unsigned long long>(fileSize));
            }
        } else {
            ImGui::TextDisabled("Tamanho indisponivel para este arquivo.");
        }
    }

    ImGui::End();
}

bool Editor::startPlayMode(Scene& scene) {
    if (playModeEnabled_) return true;
    if (!hasProject_) {
        statusMessage_ = "Abra um projeto antes de iniciar o jogo.";
        return false;
    }

    SceneSnapshot startingScene = scene.createSnapshot();
    if (!scriptSystem_.start(scene, assetDirectory(), &physicsWorld_)) {
        statusMessage_ = scriptSystem_.lastError();
        return false;
    }

    playModeSnapshot_ = std::move(startingScene);
    physicsSimulationBeforePlay_ = physicsSimulationEnabled_;
    sceneDirtyBeforePlay_ = sceneDirty_;
    selectedEntityBeforePlay_ = selectedEntity_;
    physicsSimulationEnabled_ = true;
    playModeEnabled_ = true;
    const bool mouseCaptured = nativeWindow_ && SDL_SetWindowRelativeMouseMode(nativeWindow_, true);
    statusMessage_ = scriptSystem_.lastError().empty()
        ? "Modo de jogo iniciado. Scripts Lua e fisica em execucao."
        : "Modo de jogo iniciado com avisos: " + scriptSystem_.lastError();
    if (!mouseCaptured) statusMessage_ += " Captura do mouse indisponivel.";
    return true;
}

void Editor::stopPlayMode(Scene& scene) {
    if (!playModeEnabled_) return;

    scriptSystem_.stop();
    if (nativeWindow_) SDL_SetWindowRelativeMouseMode(nativeWindow_, false);
    playModeEnabled_ = false;
    const bool hadSnapshot = playModeSnapshot_.has_value();
    const bool restored = hadSnapshot && scene.restoreSnapshot(*playModeSnapshot_);
    playModeSnapshot_.reset();
    physicsWorld_.clear();
    physicsSimulationEnabled_ = physicsSimulationBeforePlay_;
    sceneDirty_ = sceneDirtyBeforePlay_;
    selectedEntity_ = scene.exists(selectedEntityBeforePlay_)
        ? selectedEntityBeforePlay_ : InvalidEntity;

    statusMessage_ = restored
        ? "Modo de jogo parado. Cena de edicao restaurada."
        : "Modo de jogo parado. A cena temporaria nao foi restaurada.";
}

void Editor::updateScripts(Scene& scene, float deltaSeconds) {
    if (playModeEnabled_) scriptSystem_.update(scene, deltaSeconds);
}

void Editor::processInputEvent(const SDL_Event& event, Scene& scene) {
    if (!playModeEnabled_) return;
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
        const bool keyDown = event.type == SDL_EVENT_KEY_DOWN;
        const char* keyName = SDL_GetKeyName(event.key.key);
        if (keyName) scriptSystem_.setKeyDown(keyName, keyDown);
        if (keyDown && !event.key.repeat && event.key.key == SDLK_E) {
            EntityId player = InvalidEntity;
            for (EntityId id : scene.entities()) {
                const CameraComponent* camera = scene.camera(id);
                if (camera && camera->primary) { player = id; break; }
            }
            if (player != InvalidEntity) {
                EntityId target = InvalidEntity;
                std::string prompt;
                if (scriptSystem_.interactNearest(scene, player, &target, &prompt)) {
                    const NameComponent* targetName = scene.name(target);
                    statusMessage_ = prompt + ": " +
                        (targetName ? targetName->value : std::string("objeto"));
                } else {
                    statusMessage_ = "Nenhum objeto interagivel ao alcance.";
                }
            }
        }
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        const char* buttonName = nullptr;
        switch (event.button.button) {
            case SDL_BUTTON_LEFT: buttonName = "left"; break;
            case SDL_BUTTON_MIDDLE: buttonName = "middle"; break;
            case SDL_BUTTON_RIGHT: buttonName = "right"; break;
            case SDL_BUTTON_X1: buttonName = "x1"; break;
            case SDL_BUTTON_X2: buttonName = "x2"; break;
            default: break;
        }
        if (buttonName) scriptSystem_.setMouseButtonDown(
            buttonName, event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
    } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
        scriptSystem_.setMousePosition(event.motion.x, event.motion.y);
        scriptSystem_.addMouseDelta(event.motion.xrel, event.motion.yrel);
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        scriptSystem_.clearInputKeys();
        if (nativeWindow_) SDL_SetWindowRelativeMouseMode(nativeWindow_, false);
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        if (nativeWindow_) SDL_SetWindowRelativeMouseMode(nativeWindow_, true);
    }
}

void Editor::updatePhysics(Scene& scene, float deltaSeconds) {
    // The scene is the source of truth; rebuild the lightweight runtime body
    // records so save/load and undo always restore the same physics settings.
    for (EntityId id : scene.entities()) {
        const PhysicsComponent* stored = scene.physics(id);
        if (!stored) {
            physicsWorld_.removeBody(id);
            continue;
        }
        physicsWorld_.removeBody(id);
        if (stored->isRamp) {
            physicsWorld_.addRampBody(id,
                RampCollider{stored->collider.halfExtents, stored->rampRiseAxis, stored->rampRisesTowardPositive},
                RigidBody{stored->body.mass, stored->body.restitution, stored->body.velocity, false, true});
        } else {
            physicsWorld_.addBoxBody(id,
                BoxCollider{stored->collider.halfExtents},
                RigidBody{stored->body.mass, stored->body.restitution, stored->body.velocity,
                          stored->body.useGravity, stored->body.isStatic});
        }
    }
    if (!physicsSimulationEnabled_) {
        physicsWorld_.resetAccumulator();
        return;
    }
    if (physicsWorld_.step(scene, deltaSeconds) > 0) {
        for (EntityId id : scene.entities()) {
            if (const RigidBody* body = physicsWorld_.rigidBody(id)) {
                if (const PhysicsComponent* stored = scene.physics(id)) {
                    PhysicsComponent updated = *stored;
                    updated.body.velocity = body->velocity;
                    scene.setPhysics(id, updated);
                }
            }
        }
        sceneDirty_ = true;
    }
}

void Editor::processApprovedAiPlan(Scene& scene) {
    if (!hasProject_ || playModeEnabled_) return;

    const std::filesystem::path planPath =
        currentProject_.rootPath() / ".aige" / "ai" / "approved.plan";
    ApprovedPlanPreparation prepared =
        prepareApprovedPlan(currentProject_.rootPath());
    if (prepared.status == ApprovedPlanPrepareStatus::NoWork) return;
    if (prepared.status == ApprovedPlanPrepareStatus::Recovered) {
        statusMessage_ = "Recuperacao concluida: recibo confirmado e marcador temporario removido.";
        return;
    }
    if (prepared.status == ApprovedPlanPrepareStatus::RecoveryBlocked) {
        statusMessage_ = "Existe uma tarefa interrompida da IA sem confirmacao segura. " +
            prepared.message + " O plano foi preservado e nao sera executado novamente automaticamente.";
        return;
    }
    if (prepared.status == ApprovedPlanPrepareStatus::InvalidPlan) {
        statusMessage_ = "Plano da IA recusado: " + prepared.message;
        return;
    }
    if (prepared.status == ApprovedPlanPrepareStatus::ClaimFailed) {
        statusMessage_ = "Nao foi possivel reservar o plano aprovado da IA: " + prepared.message;
        return;
    }

    const std::filesystem::path processingPath = prepared.processingPath;
    const std::string taskId = prepared.taskId;
    std::vector<ApprovedPlanAction>& actions = prepared.actions;
    std::error_code filesystemError;

    const auto rejectPlan = [&](const std::string& reason) {
        std::filesystem::path rejectedPath;
        std::string quarantineError;
        if (quarantineApprovedPlanFile(processingPath, planPath,
                                       rejectedPath, quarantineError)) {
            statusMessage_ = "Plano da IA recusado: " + reason +
                " Arquivo preservado em " + rejectedPath.filename().string() + ".";
        } else {
            statusMessage_ = "Plano da IA recusado: " + reason +
                " O plano permanece em .processing: " + quarantineError;
        }
    };

    // The document reader validates the complete protocol before any filesystem work.
    // Keep project-bound path checks and Lua source validation in the editor layer.
    for (auto& action : actions) {
        if (action.type == "SET_MESH") {
            std::error_code pathError;
            const auto assetsRoot = std::filesystem::weakly_canonical(currentProject_.assetsPath(), pathError);
            if (pathError) { rejectPlan("pasta Assets indisponivel."); return; }
            const auto meshFile = std::filesystem::weakly_canonical(
                assetsRoot / std::filesystem::path(action.scriptPath), pathError);
            if (pathError || !std::filesystem::is_regular_file(meshFile, pathError) || pathError) {
                rejectPlan("modelo OBJ nao encontrado em Assets."); return;
            }
            const auto relativeCheck = std::filesystem::relative(meshFile, assetsRoot, pathError);
            if (pathError || relativeCheck.empty() || relativeCheck.is_absolute() ||
                std::any_of(relativeCheck.begin(), relativeCheck.end(), [](const auto& part) { return part == ".."; })) {
                rejectPlan("modelo OBJ fora de Assets."); return;
            }
        } else if (action.type == "ATTACH_LUA_SCRIPT" || action.type == "UPDATE_LUA_SCRIPT") {
            const bool isUpdate = action.type == "UPDATE_LUA_SCRIPT";
            std::error_code pathError;
            const auto assetsRoot = std::filesystem::weakly_canonical(currentProject_.assetsPath(), pathError);
            if (pathError) { rejectPlan("pasta Assets indisponivel."); return; }
            const auto scriptFile = std::filesystem::weakly_canonical(
                assetsRoot / std::filesystem::path(action.scriptPath), pathError);
            if (pathError || !std::filesystem::is_regular_file(scriptFile, pathError) || pathError) {
                rejectPlan("script Lua nao encontrado em Assets."); return;
            }
            const auto relativeCheck = std::filesystem::relative(scriptFile, assetsRoot, pathError);
            if (pathError || relativeCheck.empty() || relativeCheck.is_absolute() ||
                std::any_of(relativeCheck.begin(), relativeCheck.end(), [](const auto& part) { return part == ".."; })) {
                rejectPlan("script Lua fora de Assets."); return;
            }

            std::filesystem::path sourceFile = scriptFile;
            if (isUpdate) {
                const auto aiRoot = currentProject_.rootPath() / ".aige" / "ai";
                const auto stagedRoot = std::filesystem::weakly_canonical(aiRoot / "staged" / taskId, pathError);
                if (pathError) { rejectPlan("pasta de atualizacao Lua preparada indisponivel."); return; }
                auto stagedCursor = stagedRoot;
                for (const auto& part : std::filesystem::path(action.scriptPath)) {
                    stagedCursor /= part;
                    if (std::filesystem::is_symlink(stagedCursor, pathError) || pathError) {
                        rejectPlan("arquivo Lua preparado contem caminho simbolico invalido."); return;
                    }
                }
                sourceFile = std::filesystem::weakly_canonical(
                    stagedRoot / std::filesystem::path(action.scriptPath), pathError);
                if (pathError || !std::filesystem::is_regular_file(sourceFile, pathError) || pathError) {
                    rejectPlan("arquivo Lua preparado nao encontrado."); return;
                }
                const auto stagedRelative = std::filesystem::relative(sourceFile, stagedRoot, pathError);
                if (pathError || stagedRelative.empty() || stagedRelative.is_absolute() ||
                    std::any_of(stagedRelative.begin(), stagedRelative.end(), [](const auto& part) { return part == ".."; })) {
                    rejectPlan("arquivo Lua preparado fora da pasta permitida."); return;
                }
                action.stagedScriptFile = sourceFile;
                action.scriptBackupFile = aiRoot / "backups" / taskId /
                    std::filesystem::path(action.scriptPath);
                const auto backupFile = std::filesystem::weakly_canonical(action.scriptBackupFile, pathError);
                if (pathError || !std::filesystem::is_regular_file(backupFile, pathError) || pathError) {
                    rejectPlan("backup do script Lua nao encontrado."); return;
                }
                action.scriptBackupFile = backupFile;
            }

            const auto scriptSize = std::filesystem::file_size(sourceFile, pathError);
            if (pathError || scriptSize == 0 || scriptSize > 256 * 1024) {
                rejectPlan("script Lua vazio ou excede o limite de validacao (256 KB)."); return;
            }
            std::ifstream scriptInput(sourceFile, std::ios::binary);
            if (!scriptInput) { rejectPlan("nao foi possivel ler o script Lua."); return; }
            const std::string scriptSource((std::istreambuf_iterator<char>(scriptInput)),
                                           std::istreambuf_iterator<char>());
            std::string scriptError;
            if (!scriptSystem_.validateSource(scriptSource, scriptError)) {
                rejectPlan("sintaxe Lua invalida: " + scriptError); return;
            }
        }

    }

    const bool createsScene = !actions.empty() && actions.front().type == "CREATE_SCENE";
    Scene generatedScene;
    std::filesystem::path generatedScenePath;
    std::filesystem::path generatedProjectRoot;
    Scene* workingScene = &scene;
    if (createsScene) {
        const std::filesystem::path projectRoot = currentProject_.rootPath();
        const std::filesystem::path scenesDirectory = projectRoot / "Scenes";
        std::error_code sceneError;
        std::filesystem::create_directories(scenesDirectory, sceneError);
        if (sceneError) { rejectPlan("nao foi possivel preparar a pasta Scenes."); return; }
        const auto canonicalRoot = std::filesystem::weakly_canonical(projectRoot, sceneError);
        if (sceneError) { rejectPlan("pasta do projeto indisponivel."); return; }
        const auto canonicalScenes = std::filesystem::weakly_canonical(scenesDirectory, sceneError);
        if (sceneError || canonicalScenes == canonicalRoot ||
            std::mismatch(canonicalRoot.begin(), canonicalRoot.end(),
                          canonicalScenes.begin(), canonicalScenes.end()).first != canonicalRoot.end()) {
            rejectPlan("pasta Scenes fora do projeto."); return;
        }
        generatedProjectRoot = canonicalRoot;
        generatedScenePath = canonicalScenes / (actions.front().name + ".aige");
        if (std::filesystem::exists(generatedScenePath, sceneError) || sceneError) {
            rejectPlan("a cena de destino ja existe ou nao pode ser verificada."); return;
        }
        addDefaultSceneRigForApprovedPlan(generatedScene, actions);
        workingScene = &generatedScene;
    }
    Scene& activeScene = *workingScene;

    std::string applyError;
    if (!validateApprovedPlanTargets(activeScene, actions, applyError)) {
        rejectPlan(applyError);
        return;
    }
    SceneSnapshot before;
    if (!createsScene) pushUndo(activeScene);
    EntityId lastCreated = InvalidEntity;
    if (!applyApprovedPlanActions(activeScene, actions, before, lastCreated, applyError)) {
        rejectPlan(applyError);
        return;
    }

    // Preflight every destination against the approval-time backup before changing any live asset.
    const auto readBinaryFile = [](const std::filesystem::path& path, std::string& bytes) {
        std::ifstream stream(path, std::ios::binary);
        if (!stream) return false;
        bytes.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        return stream.good() || stream.eof();
    };
    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> pendingScriptUpdates;
    for (const auto& action : actions) {
        if (action.type != "UPDATE_LUA_SCRIPT") continue;
        std::error_code updateError;
        const auto assetsRoot = std::filesystem::weakly_canonical(currentProject_.assetsPath(), updateError);
        if (updateError) {
            activeScene.restoreSnapshot(before);
            rejectPlan("pasta Assets indisponivel para aplicar a atualizacao Lua.");
            return;
        }
        const auto destination = std::filesystem::weakly_canonical(
            assetsRoot / std::filesystem::path(action.scriptPath), updateError);
        if (updateError || !std::filesystem::is_regular_file(destination, updateError) || updateError) {
            activeScene.restoreSnapshot(before);
            rejectPlan("arquivo Lua original nao esta mais disponivel.");
            return;
        }
        std::string originalBytes;
        std::string approvedBytes;
        if (!readBinaryFile(destination, originalBytes) ||
            !readBinaryFile(action.scriptBackupFile, approvedBytes) ||
            originalBytes != approvedBytes) {
            activeScene.restoreSnapshot(before);
            rejectPlan("script Lua foi alterado depois da aprovacao; atualizacao cancelada para preservar as mudancas.");
            return;
        }
        pendingScriptUpdates.emplace_back(action.stagedScriptFile, destination);
    }

    // V2 batches must be durably marked as applying before the first persistent
    // asset/scene mutation. Legacy V1 plans retain their existing receipt flow.
    const auto batchJournalPath = currentProject_.rootPath() / ".aige" / "ai" / "batch.journal";
    const bool batchJournalStarted = prepared.hasBatchIdentity;
    if (batchJournalStarted) {
        std::string journalError;
        if (!beginApprovedPlanBatch(batchJournalPath, prepared.batchIdentity,
                                    prepared.contentSha256, journalError)) {
            statusMessage_ = "Lote da IA bloqueado pelo diario persistente: " + journalError +
                " O plano permanece reservado para verificacao segura.";
            return;
        }
    }

    // Commit with a same-volume Windows replace. If any replacement fails, restore prior files from backups.
    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> committedScriptUpdates;
    const auto rollbackCommittedScriptUpdates = [&]() {
        bool complete = true;
        for (auto it = committedScriptUpdates.rbegin();
             it != committedScriptUpdates.rend(); ++it) {
            const auto restoreTemp = it->first.parent_path() /
                (it->first.filename().wstring() + L"." +
                 std::filesystem::path(taskId).wstring() + L".restore.tmp");
            std::error_code restoreError;
            std::filesystem::remove(restoreTemp, restoreError);
            restoreError.clear();
            std::filesystem::copy_file(it->second, restoreTemp,
                std::filesystem::copy_options::none, restoreError);
            if (restoreError ||
                !MoveFileExW(restoreTemp.c_str(), it->first.c_str(),
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                complete = false;
                std::error_code cleanupError;
                std::filesystem::remove(restoreTemp, cleanupError);
            }
        }
        return complete;
    };
    for (const auto& action : actions) {
        if (action.type != "UPDATE_LUA_SCRIPT") continue;
        const auto destination = pendingScriptUpdates.front().second;
        pendingScriptUpdates.erase(pendingScriptUpdates.begin());
        if (!MoveFileExW(action.stagedScriptFile.c_str(), destination.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            const bool scriptRollbackComplete = rollbackCommittedScriptUpdates();
            activeScene.restoreSnapshot(before);
            rejectPlan("nao foi possivel aplicar a atualizacao Lua; a versao anterior foi restaurada.");
            if (!scriptRollbackComplete) {
                statusMessage_ += " ATENCAO: a restauracao de pelo menos um script Lua falhou; "
                                  "os backups aprovados foram preservados em .aige/ai/backups.";
            }
            return;
        }
        committedScriptUpdates.emplace_back(destination, action.scriptBackupFile);
    }

    if (createsScene) {
        if (!activeScene.saveToFile(generatedScenePath.string())) {
            const bool scriptRollbackComplete = rollbackCommittedScriptUpdates();
            activeScene.restoreSnapshot(before);
            rejectPlan("nao foi possivel salvar a nova cena; a cena anterior foi preservada.");
            if (!scriptRollbackComplete) {
                statusMessage_ += " ATENCAO: a restauracao de pelo menos um script Lua falhou; "
                                  "os backups aprovados foram preservados em .aige/ai/backups.";
            }
            return;
        }

        // A generated scene must also become the project's startup scene; otherwise
        // reopening the project would silently load the old default scene.
        Project updatedProject = currentProject_;
        const auto relativeScenePath =
            generatedScenePath.lexically_relative(generatedProjectRoot).generic_string();
        std::string projectSaveError;
        const bool validStartupScenePath =
            !relativeScenePath.empty() && updatedProject.setDefaultScene(relativeScenePath);
        if (!validStartupScenePath) {
            projectSaveError = "caminho relativo da nova cena invalido.";
        }
        if (!validStartupScenePath || !updatedProject.save(&projectSaveError)) {
            std::error_code cleanupError;
            const bool removedGeneratedScene =
                std::filesystem::remove(generatedScenePath, cleanupError);
            const bool scriptRollbackComplete = rollbackCommittedScriptUpdates();
            rejectPlan("a cena foi gerada, mas nao foi possivel defini-la como cena inicial do projeto: " +
                       projectSaveError);
            if (!removedGeneratedScene || cleanupError) {
                statusMessage_ += " O arquivo gerado foi preservado em Scenes para recuperacao manual.";
            }
            if (!scriptRollbackComplete) {
                statusMessage_ += " ATENCAO: a restauracao de pelo menos um script Lua falhou; "
                                  "os backups aprovados foram preservados em .aige/ai/backups.";
            }
            return;
        }
        currentProject_ = std::move(updatedProject);

        // Switching scenes must also tear down any runtime state owned by the old scene.
        if (playModeEnabled_) stopPlayMode(scene);
        scriptSystem_.stop();
        if (nativeWindow_) SDL_SetWindowRelativeMouseMode(nativeWindow_, false);
        playModeEnabled_ = false;
        playModeSnapshot_.reset();
        physicsWorld_.clear();
        physicsSimulationEnabled_ = false;

        scene = std::move(generatedScene);
        currentScenePath_ = generatedScenePath.string();
        undoHistory_.clear();
        redoHistory_.clear();
        sceneDirty_ = false;
        selectedEntity_ = lastCreated;
        focusAllRequest_ = true;
    } else {
        // An AI task is not complete until its scene changes survive an editor restart.
        // Scene::saveToFile writes through a temporary file and preserves the prior scene
        // if replacing it fails, so the success receipt must remain strictly after this.
        if (!activeScene.saveToFile(currentScenePath_)) {
            activeScene.restoreSnapshot(before);
            const bool scriptRollbackComplete = rollbackCommittedScriptUpdates();
            rejectPlan("nao foi possivel persistir a cena modificada; a confirmacao da IA foi cancelada.");
            if (!scriptRollbackComplete) {
                statusMessage_ += " ATENCAO: a restauracao de pelo menos um script Lua falhou; "
                                  "os backups aprovados foram preservados em .aige/ai/backups.";
            }
            return;
        }
        if (lastCreated != InvalidEntity) selectedEntity_ = lastCreated;
        sceneDirty_ = false;
    }
    statusMessage_ = createsScene
        ? "IA criou e abriu a cena " + generatedScenePath.filename().string() + " com " +
            std::to_string(actions.size() - 1) + " acao(oes) de construcao. Tarefa: " + taskId
        : "IA aplicou " + std::to_string(actions.size()) +
            " acao(oes) aprovadas na cena. Tarefa: " + taskId;
    std::string receiptError;
    if (!completeApprovedPlan(prepared, currentProject_.rootPath(), receiptError)) {
        statusMessage_ = "Cena aplicada, mas a confirmacao da IA falhou: " +
                         receiptError + " O plano foi preservado em .processing.";
        return;
    }
    if (batchJournalStarted &&
        !completeApprovedPlanBatch(batchJournalPath, prepared.batchIdentity,
                                   prepared.contentSha256, receiptError)) {
        statusMessage_ = "Lote aplicado e recibo publicado, mas o diario nao confirmou a conclusao: " +
            receiptError + " A proxima etapa permanecera bloqueada para evitar repeticao.";
        return;
    }
}

void Editor::render(Scene& scene) {
    if (!initialized_) return;

    drawMenuBar(scene);
    processApprovedAiPlan(scene);

    ImGuiIO& io = ImGui::GetIO();
    if (!io.WantTextInput && !io.WantCaptureKeyboard && hasProject_ &&
        ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
        assetsRefreshRequested_ = true;
        statusMessage_ = "Atualizando lista de assets (F5)...";
    }

    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F2, false) &&
        selectedEntity_ != InvalidEntity && scene.exists(selectedEntity_)) {
        focusSelectedName_ = true;
    }

    if (!io.WantTextInput && !io.WantCaptureKeyboard &&
        ImGui::IsKeyPressed(ImGuiKey_Delete, false) &&
        selectedEntity_ != InvalidEntity && scene.exists(selectedEntity_)) {
        pushUndo(scene);
        scene.destroyEntity(selectedEntity_);
        physicsWorld_.removeBody(selectedEntity_);
        selectedEntity_ = InvalidEntity;
        sceneDirty_ = true;
        statusMessage_ = "Objeto excluido (Delete).";
    }

    if (io.KeyCtrl && !io.WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) focusHierarchyFilter_ = true;
        if (ImGui::IsKeyPressed(ImGuiKey_1, false)) transformMode_ = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_2, false)) transformMode_ = 1;
        if (ImGui::IsKeyPressed(ImGuiKey_3, false)) transformMode_ = 2;
    }

    if (!io.WantCaptureKeyboard && selectedEntity_ != InvalidEntity) {
        TransformComponent* selectedTransform = scene.transform(selectedEntity_);
        if (selectedTransform) {
            const bool transformKeyPressed =
                ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) ||
                ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) ||
                ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) ||
                ImGui::IsKeyPressed(ImGuiKey_DownArrow, false) ||
                ImGui::IsKeyPressed(ImGuiKey_PageUp, false) ||
                ImGui::IsKeyPressed(ImGuiKey_PageDown, false);
            if (transformKeyPressed) {
                const Transform previous = selectedTransform->value;
                constexpr float maxPosition = 1000000.0f;
                constexpr float maxRotation = glm::radians(360000.0f);
                constexpr float minScale = 0.01f;
                constexpr float maxScale = 100.0f;
                constexpr float moveStep = 0.1f;
                constexpr float rotateStep = 0.08726646f;
                constexpr float scaleStep = 0.1f;
                const float step = transformMode_ == 0 ? moveStep :
                                   transformMode_ == 1 ? rotateStep : scaleStep;
                glm::vec3* target = transformMode_ == 0 ? &selectedTransform->value.position :
                                    transformMode_ == 1 ? &selectedTransform->value.rotationEuler :
                                                         &selectedTransform->value.scale;
                if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) (*target).x -= step;
                if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) (*target).x += step;
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false)) (*target).z -= step;
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) (*target).z += step;
                if (ImGui::IsKeyPressed(ImGuiKey_PageUp, false)) (*target).y += step;
                if (ImGui::IsKeyPressed(ImGuiKey_PageDown, false)) (*target).y -= step;

                if (transformMode_ == 0) {
                    selectedTransform->value.position = glm::clamp(
                        selectedTransform->value.position,
                        glm::vec3(-maxPosition), glm::vec3(maxPosition));
                } else if (transformMode_ == 1) {
                    selectedTransform->value.rotationEuler = glm::clamp(
                        selectedTransform->value.rotationEuler,
                        glm::vec3(-maxRotation), glm::vec3(maxRotation));
                } else {
                    selectedTransform->value.scale = glm::clamp(
                        selectedTransform->value.scale,
                        glm::vec3(minScale), glm::vec3(maxScale));
                }

                const Transform& current = selectedTransform->value;
                if (current.position != previous.position ||
                    current.rotationEuler != previous.rotationEuler ||
                    current.scale != previous.scale) {
                    pushUndo(scene, selectedEntity_, previous);
                    sceneDirty_ = true;
                }
            }
        }
    }

    // Keep the 3D renderer visible in the central dock node and arrange editor
    // tools around it on first launch. Existing user layouts remain untouched.
    ImGuiViewport* mainViewport = ImGui::GetMainViewport();
    const ImGuiID dockspaceId = ImGui::GetID("AIGEEditorDockSpace");
    ImGui::DockSpaceOverViewport(
        dockspaceId,
        mainViewport,
        ImGuiDockNodeFlags_PassthruCentralNode
    );

    ImGuiDockNode* rootDockNode = ImGui::DockBuilderGetNode(dockspaceId);
    if (rootDockNode == nullptr || !rootDockNode->IsSplitNode()) {
        ImGui::DockBuilderRemoveNode(dockspaceId);
        ImGui::DockBuilderAddNode(
            dockspaceId,
            ImGuiDockNodeFlags_DockSpace | ImGuiDockNodeFlags_PassthruCentralNode
        );
        ImGui::DockBuilderSetNodeSize(dockspaceId, mainViewport->WorkSize);

        ImGuiID centerNode = dockspaceId;
        const ImGuiID leftNode = ImGui::DockBuilderSplitNode(
            centerNode, ImGuiDir_Left, 0.20f, nullptr, &centerNode);
        const ImGuiID rightNode = ImGui::DockBuilderSplitNode(
            centerNode, ImGuiDir_Right, 0.24f, nullptr, &centerNode);
        const ImGuiID bottomNode = ImGui::DockBuilderSplitNode(
            centerNode, ImGuiDir_Down, 0.20f, nullptr, &centerNode);

        ImGui::DockBuilderDockWindow("Hierarquia###Hierarchy", leftNode);
        ImGui::DockBuilderDockWindow("Recursos###Assets", leftNode);
        ImGui::DockBuilderDockWindow("Inspetor###Inspector", rightNode);
        ImGui::DockBuilderDockWindow("Criar com IA", rightNode);
        ImGui::DockBuilderDockWindow("Console", bottomNode);
        ImGui::DockBuilderFinish(dockspaceId);
    }

    drawHierarchy(scene);
    drawInspector(scene);
    drawAssetsPanel(scene);
    drawAiPanel();
    drawConsole();

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void Editor::shutdown() {
    if (!initialized_) return;
    if (nativeWindow_) SDL_SetWindowRelativeMouseMode(nativeWindow_, false);
    physicsWorld_.clear();
    scriptSystem_.stop();
    playModeEnabled_ = false;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
}

}
