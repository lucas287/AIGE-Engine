#include "aige/assets/ObjLoader.hpp"

#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string_view>
#include <system_error>

namespace aige {
namespace {

constexpr std::size_t MaxPositions = 1'000'000;
constexpr std::size_t MaxFaceVertices = 100'000;

bool parseFaceIndex(std::string_view token, std::size_t positionCount,
                    std::uint32_t& output) {
    const std::size_t slash = token.find('/');
    token = token.substr(0, slash);
    if (token.empty()) return false;

    int value = 0;
    const auto result = std::from_chars(token.data(), token.data() + token.size(), value);
    if (result.ec != std::errc{} || result.ptr != token.data() + token.size() || value == 0)
        return false;

    const long long resolved = value > 0
        ? static_cast<long long>(value) - 1
        : static_cast<long long>(positionCount) + value;
    if (resolved < 0 || resolved >= static_cast<long long>(positionCount) ||
        resolved > static_cast<long long>(UINT32_MAX))
        return false;

    output = static_cast<std::uint32_t>(resolved);
    return true;
}

void setError(std::string* error, const std::string& message) {
    if (error) *error = message;
}

} // namespace

bool ObjLoader::load(const std::filesystem::path& file, ObjMeshData& output,
                     std::string* error) {
    std::ifstream input(file);
    if (!input) {
        setError(error, "Nao foi possivel abrir o arquivo OBJ.");
        return false;
    }

    ObjMeshData parsed;
    std::string line;
    std::size_t lineNumber = 0;

    while (std::getline(input, line)) {
        ++lineNumber;
        const std::size_t comment = line.find('#');
        if (comment != std::string::npos) line.resize(comment);

        std::istringstream stream(line);
        std::string tag;
        if (!(stream >> tag)) continue;

        if (tag == "v") {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (!(stream >> x >> y >> z) ||
                !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
                setError(error, "Vertice invalido na linha " + std::to_string(lineNumber) + ".");
                return false;
            }
            if (parsed.positions.size() / 3 >= MaxPositions) {
                setError(error, "O arquivo OBJ excede o limite de vertices.");
                return false;
            }
            parsed.positions.insert(parsed.positions.end(), {x, y, z});
        } else if (tag == "f") {
            std::vector<std::uint32_t> face;
            std::string token;
            while (stream >> token) {
                std::uint32_t index = 0;
                if (!parseFaceIndex(token, parsed.positions.size() / 3, index)) {
                    setError(error, "Indice de face invalido na linha " +
                                    std::to_string(lineNumber) + ".");
                    return false;
                }
                face.push_back(index);
                if (face.size() > MaxFaceVertices) {
                    setError(error, "Face OBJ excede o limite de vertices.");
                    return false;
                }
            }
            if (face.size() < 3) {
                setError(error, "Face com menos de 3 vertices na linha " +
                                std::to_string(lineNumber) + ".");
                return false;
            }

            for (std::size_t i = 1; i + 1 < face.size(); ++i) {
                parsed.indices.push_back(face[0]);
                parsed.indices.push_back(face[i]);
                parsed.indices.push_back(face[i + 1]);
            }
        }
        // Other OBJ records (UVs, normals, materials and groups) are ignored for now.
    }

    if (!input.eof() && input.fail()) {
        setError(error, "Erro durante a leitura do arquivo OBJ.");
        return false;
    }
    if (parsed.positions.empty() || parsed.indices.empty()) {
        setError(error, "O OBJ nao contem uma malha triangular valida.");
        return false;
    }

    output = std::move(parsed);
    if (error) error->clear();
    return true;
}

} // namespace aige
