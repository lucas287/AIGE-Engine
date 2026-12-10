#pragma once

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
        std::string* error = nullptr
    );

    static AssetType classify(const std::filesystem::path& path);
    static bool isSupported(const std::filesystem::path& path);
};

} // namespace aige
