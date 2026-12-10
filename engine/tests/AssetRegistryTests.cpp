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

void touch(const std::filesystem::path& path) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << "test";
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

    std::filesystem::remove_all(root, ec);
    if (failures != 0) return 1;
    std::cout << "All asset registry tests passed.\n";
    return 0;
}
