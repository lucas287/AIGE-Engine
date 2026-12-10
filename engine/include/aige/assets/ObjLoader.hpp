#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace aige {

struct ObjMeshData {
    // Three consecutive floats per vertex: X, Y, Z.
    std::vector<float> positions;
    // Two consecutive floats per vertex: U, V. Always matches positions.
    std::vector<float> texcoords;
    // Triangle indices into positions and texcoords.
    std::vector<std::uint32_t> indices;
};

class ObjLoader {
public:
    static bool load(
        const std::filesystem::path& file,
        ObjMeshData& output,
        std::string* error = nullptr
    );
};

} // namespace aige
