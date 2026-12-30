#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace aige {

enum class AssetType {
    Model,
    Texture,
    Audio,
    Material,
    Script,
    Unknown
};

struct AssetEntry {
    std::filesystem::path relativePath;
    AssetType type{AssetType::Model};
    std::string extension;
};

class AssetRegistry {
public:
    static bool scan(
        const std::filesystem::path& assetsDirectory,
        std::vector<AssetEntry>& output,
        std::string* error = nullptr,
        std::size_t maxEntries = 10000
    );

    // Copies one supported file into the Assets root without overwriting existing files.
    // On success, outputRelativePath receives the imported file name.
    static bool importFile(
        const std::filesystem::path& sourceFile,
        const std::filesystem::path& assetsDirectory,
        std::filesystem::path& outputRelativePath,
        std::string* error = nullptr,
        bool organizeByType = false
    );

    static AssetType classify(const std::filesystem::path& path);
    static bool isSupported(const std::filesystem::path& path);
};

} // namespace aige
