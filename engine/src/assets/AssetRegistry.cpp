#include "aige/assets/AssetRegistry.hpp"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace aige {
namespace {

void setError(std::string* output, const std::string& message) {
    if (output) *output = message;
}

bool ensureDirectoryIsNotSymlink(
    const std::filesystem::path& directory,
    const char* description,
    std::string* error
) {
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(directory, ec);
    if (ec || std::filesystem::is_symlink(status) ||
        !std::filesystem::is_directory(status)) {
        const std::string reason = ec ? ec.message() :
            (std::filesystem::is_symlink(status) ? "symbolic links are not allowed" :
                                                   "path is not a directory");
        setError(error, std::string(description) + ": " + reason);
        return false;
    }
    return true;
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
    return classify(path) != AssetType::Unknown;
}

bool AssetRegistry::importFile(
    const std::filesystem::path& sourceFile,
    const std::filesystem::path& assetsDirectory,
    std::filesystem::path& outputRelativePath,
    std::string* error,
    bool organizeByType
) {
    std::error_code ec;
    if (sourceFile.empty() || !std::filesystem::is_regular_file(
            std::filesystem::symlink_status(sourceFile, ec)) || ec) {
        setError(error, "Source asset does not exist or is not a regular file.");
        return false;
    }

    if (!isSupported(sourceFile)) {
        setError(error, "Unsupported asset file extension.");
        return false;
    }

    if (assetsDirectory.empty()) {
        setError(error, "Assets directory path is empty.");
        return false;
    }

    std::filesystem::create_directories(assetsDirectory, ec);
    if (ec) {
        setError(error, "Could not create Assets directory: " + ec.message());
        return false;
    }
    if (!ensureDirectoryIsNotSymlink(assetsDirectory, "Assets directory is unsafe", error)) {
        return false;
    }

    const auto filename = sourceFile.filename();
    const auto stem = filename.stem().string();
    const auto extension = filename.extension().string();
    std::filesystem::path destinationDirectory = assetsDirectory;
    if (organizeByType) {
        switch (classify(sourceFile)) {
            case AssetType::Model: destinationDirectory /= "Models"; break;
            case AssetType::Texture: destinationDirectory /= "Textures"; break;
            case AssetType::Audio: destinationDirectory /= "Audio"; break;
            case AssetType::Material: destinationDirectory /= "Materials"; break;
            case AssetType::Script: destinationDirectory /= "Scripts"; break;
            case AssetType::Unknown: break;
        }
        std::filesystem::create_directories(destinationDirectory, ec);
        if (ec) {
            setError(error, "Could not create asset category directory: " + ec.message());
            return false;
        }
        if (!ensureDirectoryIsNotSymlink(
                destinationDirectory, "Asset category directory is unsafe", error)) {
            return false;
        }
    }
    std::filesystem::path destination = destinationDirectory / filename;

    for (unsigned int suffix = 1; std::filesystem::exists(destination, ec); ++suffix) {
        if (ec) {
            setError(error, "Could not inspect destination file: " + ec.message());
            return false;
        }
        destination = destinationDirectory /
            (stem + "_" + std::to_string(suffix) + extension);
        if (suffix == 100000) {
            setError(error, "Could not find an available destination filename.");
            return false;
        }
    }
    if (ec) {
        setError(error, "Could not inspect destination file: " + ec.message());
        return false;
    }

    std::filesystem::copy_file(sourceFile, destination,
        std::filesystem::copy_options::none, ec);
    if (ec) {
        setError(error, "Could not import asset: " + ec.message());
        return false;
    }

    outputRelativePath = organizeByType
        ? destination.lexically_relative(assetsDirectory)
        : destination.filename();
    return true;
}

bool AssetRegistry::scan(
    const std::filesystem::path& assetsDirectory,
    std::vector<AssetEntry>& output,
    std::string* error,
    std::size_t maxEntries
) {
    if (maxEntries == 0) {
        setError(error, "Asset scan limit must be greater than zero.");
        return false;
    }

    std::error_code ec;
    if (assetsDirectory.empty()) {
        setError(error, "Assets directory does not exist or is not accessible.");
        return false;
    }
    if (!ensureDirectoryIsNotSymlink(
            assetsDirectory, "Assets directory is unsafe", error)) {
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

    std::size_t visitedEntries = 0;
    while (iterator != end) {
        if (visitedEntries >= maxEntries) {
            setError(error, "Asset scan limit exceeded; narrow the Assets folder or increase the limit.");
            return false;
        }
        ++visitedEntries;

        const auto entry = *iterator;
        std::error_code entryError;
        const auto status = entry.symlink_status(entryError);

        if (!entryError && !std::filesystem::is_symlink(status) &&
            std::filesystem::is_regular_file(status) &&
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
