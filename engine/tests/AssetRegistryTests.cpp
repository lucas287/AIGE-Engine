#include "aige/assets/AssetRegistry.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        ++failures;
        std::cerr << "[FAIL] " << message << '\n';
    }
}

void touch(const std::filesystem::path& path, const std::string& content = "test") {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << content;
}
}

int main() {
    const auto root = std::filesystem::temp_directory_path() / "aige_asset_registry_tests";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root / "Assets", ec);

    touch(root / "Assets" / "Models" / "hero.glb");
    touch(root / "Assets" / "Models" / "environment.OBJ");
    touch(root / "Assets" / "Textures" / "albedo.png");
    touch(root / "Assets" / "Audio" / "theme.ogg");
    touch(root / "Assets" / "Materials" / "stone.mat");
    touch(root / "Assets" / "Scripts" / "logic.lua");
    touch(root / "Assets" / "Notes" / "readme.txt");

    std::vector<aige::AssetEntry> assets;
    std::string error;
    expect(aige::AssetRegistry::scan(root / "Assets", assets, &error),
           "scan existing Assets directory");
    expect(assets.size() == 6, "only supported asset files are indexed");
    expect(assets.size() >= 1 && assets.front().relativePath.generic_string() ==
           "Audio/theme.ogg", "asset entries are sorted by relative path");

    bool uppercaseObjHasNormalizedExtension = false;
    for (const auto& asset : assets) {
        if (asset.relativePath.generic_string() == "Models/environment.OBJ") {
            uppercaseObjHasNormalizedExtension = asset.type == aige::AssetType::Model &&
                asset.extension == ".obj";
        }
    }
    expect(uppercaseObjHasNormalizedExtension,
           "uppercase OBJ extensions are normalized for editor selection");

    expect(aige::AssetRegistry::classify("mesh.GLB") == aige::AssetType::Model,
           "model extension classification is case insensitive");
    expect(aige::AssetRegistry::classify("image.PNG") == aige::AssetType::Texture,
           "texture extension classification");
    expect(aige::AssetRegistry::classify("sound.wav") == aige::AssetType::Audio,
           "audio extension classification");
    expect(!aige::AssetRegistry::isSupported("document.pdf"),
           "unsupported extensions are ignored");

    const auto previousSize = assets.size();
    expect(!aige::AssetRegistry::scan(root / "Missing", assets, &error),
           "missing Assets directory is rejected");
    expect(assets.size() == previousSize,
           "failed scan does not replace the previous registry result");

    error.clear();
    expect(!aige::AssetRegistry::scan(root / "Assets", assets, &error, 1),
           "asset scan stops when the configured entry limit is exceeded");
    expect(error.find("limit exceeded") != std::string::npos,
           "asset scan limit reports a clear error");
    expect(assets.size() == previousSize,
           "asset scan limit failure preserves the previous registry result");

    error.clear();
    expect(!aige::AssetRegistry::scan(root / "Assets", assets, &error, 0),
           "zero asset scan limit is rejected");
    expect(assets.size() == previousSize,
           "zero scan limit does not replace the previous registry result");

    const auto importSource = root / "External" / "character.glb";
    touch(importSource, "model-data");
    std::filesystem::path importedPath;
    expect(aige::AssetRegistry::importFile(importSource, root / "Assets",
           importedPath, &error), "supported file imports successfully");
    expect(importedPath == "character.glb", "import returns a relative file name");
    expect(std::filesystem::exists(root / "Assets" / importedPath),
           "imported file exists in Assets");
    expect(std::filesystem::file_size(root / "Assets" / importedPath) == 10,
           "imported file contents are preserved");

    const auto collisionSource = root / "External" / "character-copy.glb";
    touch(collisionSource, "second");
    std::filesystem::path collisionPath;
    expect(aige::AssetRegistry::importFile(collisionSource, root / "Assets",
           collisionPath, &error), "file with same base name can be imported");
    expect(collisionPath == "character-copy.glb",
           "different names remain unchanged");

    const auto duplicateSource = root / "External" / "character.glb";
    std::filesystem::path duplicatePath;
    expect(aige::AssetRegistry::importFile(duplicateSource, root / "Assets",
           duplicatePath, &error), "duplicate filename imports with a safe suffix");
    expect(duplicatePath == "character_1.glb",
           "existing asset is not overwritten and gets a unique suffix");
    expect(std::filesystem::file_size(root / "Assets" / "character.glb") == 10,
           "original asset remains unchanged");

    const auto organizedModel = root / "External" / "oak.obj";
    touch(organizedModel, "obj-data");
    std::filesystem::path organizedModelPath;
    expect(aige::AssetRegistry::importFile(organizedModel, root / "Assets",
           organizedModelPath, &error, true),
           "organized model import succeeds");
    expect(organizedModelPath.generic_string() == "Models/oak.obj",
           "organized model import uses the Models category");
    expect(std::filesystem::exists(root / "Assets" / "Models" / "oak.obj"),
           "organized model is stored inside Assets/Models");

    const auto organizedTexture = root / "External" / "bark.png";
    touch(organizedTexture, "image-data");
    std::filesystem::path organizedTexturePath;
    expect(aige::AssetRegistry::importFile(organizedTexture, root / "Assets",
           organizedTexturePath, &error, true),
           "organized texture import succeeds");
    expect(organizedTexturePath.generic_string() == "Textures/bark.png",
           "organized texture import uses the Textures category");

    const auto duplicateOrganizedTexture = root / "External" / "bark.png";
    std::filesystem::path duplicateOrganizedTexturePath;
    expect(aige::AssetRegistry::importFile(duplicateOrganizedTexture, root / "Assets",
           duplicateOrganizedTexturePath, &error, true),
           "duplicate organized texture import succeeds");
    expect(duplicateOrganizedTexturePath.generic_string() == "Textures/bark_1.png",
           "duplicate organized imports keep their category and receive a unique suffix");
    expect(std::filesystem::exists(root / "Assets" / "Textures" / "bark_1.png"),
           "duplicate organized asset is stored in the correct category");

    const auto linkedScanRoot = root / "LinkedScanRoot";
    std::error_code symlinkError;
    std::filesystem::create_directory_symlink(root / "Assets", linkedScanRoot, symlinkError);
    if (!symlinkError) {
        error.clear();
        expect(!aige::AssetRegistry::scan(linkedScanRoot, assets, &error),
               "asset scan rejects an Assets root that is a symlink");
        expect(error.find("unsafe") != std::string::npos,
               "symlinked scan root reports a clear safety error");
        expect(assets.size() == previousSize,
               "rejected symlink scan preserves the previous registry result");
        std::filesystem::remove(linkedScanRoot, symlinkError);
    }

    const auto linkedAssets = root / "LinkedAssets";
    std::filesystem::create_directory_symlink(root / "External", linkedAssets, symlinkError);
    if (!symlinkError) {
        std::filesystem::path linkedImportPath;
        error.clear();
        expect(!aige::AssetRegistry::importFile(
                   organizedTexture, linkedAssets, linkedImportPath, &error, true),
               "asset import rejects an Assets directory that is a symlink");
        expect(error.find("unsafe") != std::string::npos,
               "symlinked Assets directory reports a clear safety error");
        std::filesystem::remove(linkedAssets, symlinkError);
    }

    const auto linkedCategoryAssets = root / "LinkedCategoryAssets";
    std::filesystem::create_directories(linkedCategoryAssets, symlinkError);
    if (!symlinkError) {
        std::filesystem::create_directory_symlink(
            root / "External", linkedCategoryAssets / "Textures", symlinkError);
        if (!symlinkError) {
            std::filesystem::path linkedCategoryImportPath;
            error.clear();
            expect(!aige::AssetRegistry::importFile(
                       organizedTexture, linkedCategoryAssets,
                       linkedCategoryImportPath, &error, true),
                   "organized import rejects a symlinked category directory");
            expect(error.find("unsafe") != std::string::npos,
                   "symlinked category directory reports a clear safety error");
            std::filesystem::remove(linkedCategoryAssets / "Textures", symlinkError);
        }
    }

    std::filesystem::path rejectedPath;
    expect(!aige::AssetRegistry::importFile(root / "Assets" / "Notes" / "readme.txt",
           root / "Assets", rejectedPath, &error),
           "unsupported file import is rejected");
    expect(!aige::AssetRegistry::importFile(root / "External" / "missing.obj",
           root / "Assets", rejectedPath, &error),
           "missing source file is rejected");

    std::filesystem::remove_all(root, ec);
    if (failures != 0) return 1;
    std::cout << "All asset registry tests passed.\n";
    return 0;
}
