#include "aige/assets/AssetRegistry.hpp"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace aige {
namespace {

void setError(std::string* output, const std::string& message) {
    if (output) *output = message;
}

std::string lowerExtension(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return extension;
}

} // namespace

AssetType AssetRegistry::classify(const std::filesystem::path& path) {
    const std::string extension = lowerExtension(path);

    if (extension == ".obj" || extension == ".gltf" || extension == ".glb" ||
        extension == ".fbx") return AssetType::Model;

    if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
        extension == ".tga" || extension == ".bmp" || extension == ".hdr")
        return AssetType::Texture;

    if (extension == ".wav" || extension == ".ogg" || extension == ".mp3" ||
        extension == ".flac") return AssetType::Audio;

    if (extension == ".aigematerial" || extension == ".mat")
        return AssetType::Material;

    if (extension == ".lua") return AssetType::Script;

    return AssetType::Unknown;
}

bool AssetRegistry::isSupported(const std::filesystem::path& path) {
    const std::string extension = lowerExtension(path);
    return extension == ".obj" || extension == ".gltf" || extension == ".glb" ||
        extension == ".fbx" || extension == ".png" || extension == ".jpg" ||
        extension == ".jpeg" || extension == ".tga" || extension == ".bmp" ||
        extension == ".hdr" || extension == ".wav" || extension == ".ogg" ||
        extension == ".mp3" || extension == ".flac" ||
        extension == ".aigematerial" || extension == ".mat" || extension == ".lua";
}

bool AssetRegistry::scan(
    const std::filesystem::path& assetsDirectory,
    std::vector<AssetEntry>& output,
    std::string* error
) {
    std::error_code ec;
    if (assetsDirectory.empty() ||
        !std::filesystem::is_directory(assetsDirectory, ec) || ec) {
        setError(error, "Assets directory does not exist or is not accessible.");
        return false;
    }

    std::vector<AssetEntry> discovered;
    std::filesystem::recursive_directory_iterator iterator(
        assetsDirectory,
        std::filesystem::directory_options::skip_permission_denied,
        ec
    );
    const std::filesystem::recursive_directory_iterator end;

    if (ec) {
        setError(error, "Could not scan Assets directory: " + ec.message());
        return false;
    }

    while (iterator != end) {
        const auto entry = *iterator;
        std::error_code entryError;
        const auto status = entry.symlink_status(entryError);

        if (!entryError && std::filesystem::is_symlink(status)) {
            if (entry.is_directory(entryError)) iterator.disable_recursion_pending();
        } else if (!entryError && std::filesystem::is_regular_file(status) &&
                   isSupported(entry.path())) {
            auto relative = std::filesystem::relative(entry.path(), assetsDirectory, entryError);
            if (!entryError) {
                relative = relative.lexically_normal();
                discovered.push_back({relative, classify(entry.path()), lowerExtension(entry.path())});
            }
        }

        iterator.increment(ec);
        if (ec) {
            setError(error, "Error while scanning Assets directory: " + ec.message());
            return false;
        }
    }

    std::sort(discovered.begin(), discovered.end(),
        [](const AssetEntry& left, const AssetEntry& right) {
            return left.relativePath.generic_string() < right.relativePath.generic_string();
        });

    output = std::move(discovered);
    return true;
}

} // namespace aige
