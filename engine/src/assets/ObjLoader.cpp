#include "aige/assets/ObjLoader.hpp"

#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <limits>

namespace aige {
namespace {

constexpr std::size_t MaxPositions = 1'000'000;
constexpr std::size_t MaxTexcoords = 1'000'000;
constexpr std::size_t MaxFaceVertices = 100'000;
constexpr std::size_t MaxIndices = 3'000'000; // One million triangles per imported mesh.

bool parseIndex(std::string_view token, std::size_t count, std::uint32_t& output) {
    if (token.empty()) return false;
    int value = 0;
    const auto result = std::from_chars(token.data(), token.data() + token.size(), value);
    if (result.ec != std::errc{} || result.ptr != token.data() + token.size() || value == 0)
        return false;
    const long long resolved = value > 0
        ? static_cast<long long>(value) - 1
        : static_cast<long long>(count) + value;
    if (resolved < 0 || resolved >= static_cast<long long>(count) ||
        resolved > static_cast<long long>(UINT32_MAX)) return false;
    output = static_cast<std::uint32_t>(resolved);
    return true;
}

struct FaceVertex {
    std::uint32_t position{0};
    std::int64_t texcoord{-1};
};

bool parseFaceVertex(std::string_view token, std::size_t positionCount,
                     std::size_t texcoordCount, FaceVertex& output) {
    const std::size_t firstSlash = token.find('/');
    const std::string_view positionToken = token.substr(0, firstSlash);
    if (!parseIndex(positionToken, positionCount, output.position)) return false;
    if (firstSlash == std::string_view::npos) {
        output.texcoord = -1;
        return true;
    }
    const std::size_t secondSlash = token.find('/', firstSlash + 1);
    const std::string_view texcoordToken = token.substr(
        firstSlash + 1,
        secondSlash == std::string_view::npos ? std::string_view::npos
                                              : secondSlash - firstSlash - 1);
    if (texcoordToken.empty()) {
        output.texcoord = -1;
        return true;
    }
    std::uint32_t texcoordIndex = 0;
    if (!parseIndex(texcoordToken, texcoordCount, texcoordIndex)) return false;
    output.texcoord = static_cast<std::int64_t>(texcoordIndex);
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

    std::vector<float> sourcePositions;
    std::vector<float> sourceTexcoords;
    ObjMeshData parsed;
    std::unordered_map<std::uint64_t, std::uint32_t> vertexMap;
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
            if (!(stream >> x >> y >> z) || !std::isfinite(x) ||
                !std::isfinite(y) || !std::isfinite(z)) {
                setError(error, "Vertice invalido na linha " + std::to_string(lineNumber) + ".");
                return false;
            }
            if (sourcePositions.size() / 3 >= MaxPositions) {
                setError(error, "O arquivo OBJ excede o limite de vertices.");
                return false;
            }
            sourcePositions.insert(sourcePositions.end(), {x, y, z});
        } else if (tag == "vt") {
            float u = 0.0f, v = 0.0f;
            if (!(stream >> u >> v) || !std::isfinite(u) || !std::isfinite(v)) {
                setError(error, "Coordenada UV invalida na linha " + std::to_string(lineNumber) + ".");
                return false;
            }
            if (sourceTexcoords.size() / 2 >= MaxTexcoords) {
                setError(error, "O arquivo OBJ excede o limite de coordenadas UV.");
                return false;
            }
            sourceTexcoords.insert(sourceTexcoords.end(), {u, v});
        } else if (tag == "f") {
            std::vector<std::uint32_t> face;
            std::string token;
            while (stream >> token) {
                FaceVertex vertex;
                if (!parseFaceVertex(token, sourcePositions.size() / 3,
                                     sourceTexcoords.size() / 2, vertex)) {
                    setError(error, "Indice de face invalido na linha " +
                                    std::to_string(lineNumber) + ".");
                    return false;
                }
                const std::uint64_t uvKey = static_cast<std::uint64_t>(vertex.texcoord + 1);
                const std::uint64_t key = (static_cast<std::uint64_t>(vertex.position) << 32) | uvKey;
                auto found = vertexMap.find(key);
                if (found == vertexMap.end()) {
                    if (parsed.positions.size() / 3 >= MaxPositions ||
                        parsed.positions.size() / 3 >= static_cast<std::size_t>(UINT32_MAX)) {
                        setError(error, "A malha OBJ excede o limite de vertices unicos.");
                        return false;
                    }
                    const std::size_t positionOffset = static_cast<std::size_t>(vertex.position) * 3;
                    parsed.positions.insert(parsed.positions.end(), {
                        sourcePositions[positionOffset], sourcePositions[positionOffset + 1],
                        sourcePositions[positionOffset + 2]});
                    if (vertex.texcoord >= 0) {
                        const std::size_t uvOffset = static_cast<std::size_t>(vertex.texcoord) * 2;
                        parsed.texcoords.insert(parsed.texcoords.end(), {
                            sourceTexcoords[uvOffset], sourceTexcoords[uvOffset + 1]});
                    } else {
                        parsed.texcoords.insert(parsed.texcoords.end(), {0.0f, 0.0f});
                    }
                    const auto index = static_cast<std::uint32_t>(parsed.positions.size() / 3 - 1);
                    found = vertexMap.emplace(key, index).first;
                }
                face.push_back(found->second);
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
            const std::size_t addedIndices = (face.size() - 2) * 3;
            if (addedIndices > MaxIndices - parsed.indices.size()) {
                setError(error, "A malha OBJ excede o limite de triangulos.");
                return false;
            }
            for (std::size_t i = 1; i + 1 < face.size(); ++i) {
                parsed.indices.push_back(face[0]);
                parsed.indices.push_back(face[i]);
                parsed.indices.push_back(face[i + 1]);
            }
        }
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
