#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace aige {

struct ObjMeshData {
    // Three consecutive floats per vertex: X, Y, Z.
    std::vector<float> positions;
    // Triangle indices into positions.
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
