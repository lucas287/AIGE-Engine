#include "aige/assets/ImageLoader.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

bool writeBmp(const std::filesystem::path& path) {
    // A 1x1, 24-bit BMP containing RGB(17, 34, 51).
    const std::array<std::uint8_t, 58> bytes = {
        0x42,0x4D, 0x3A,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x36,0x00,0x00,0x00,
        0x28,0x00,0x00,0x00, 0x01,0x00,0x00,0x00, 0x01,0x00,0x00,0x00,
        0x01,0x00, 0x18,0x00, 0x00,0x00,0x00,0x00, 0x04,0x00,0x00,0x00,
        0x13,0x0B,0x00,0x00, 0x13,0x0B,0x00,0x00, 0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00, 0x33,0x22,0x11,0x00
    };
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    return file.good();
}

bool testBmpDecode(const std::filesystem::path& directory) {
    const auto path = directory / "pixel.bmp";
    if (!writeBmp(path)) return false;

    aige::ImageData image;
    std::string error;
    if (!aige::ImageLoader::load(path, image, &error)) {
        std::cerr << "BMP decode failed: " << error << '\n';
        return false;
    }

    return image.width == 1 && image.height == 1 && image.channels == 4 &&
           image.pixels.size() == 4 &&
           image.pixels[0] == 0x11 && image.pixels[1] == 0x22 &&
           image.pixels[2] == 0x33 && image.pixels[3] == 0xFF;
}

bool testInvalidFile(const std::filesystem::path& directory) {
    const auto path = directory / "invalid.png";
    {
        std::ofstream file(path, std::ios::binary);
        file << "not an image";
    }

    aige::ImageData image;
    image.width = 77;
    std::string error;
    return !aige::ImageLoader::load(path, image, &error) &&
           !error.empty() && image.width == 77;
}

bool testMissingFile(const std::filesystem::path& directory) {
    aige::ImageData image;
    std::string error;
    return !aige::ImageLoader::load(directory / "missing.png", image, &error) &&
           !error.empty();
}

} // namespace

int main() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = std::filesystem::temp_directory_path() /
        ("aige_image_loader_tests_" + std::to_string(stamp));
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec) {
        std::cerr << "Could not create test directory: " << ec.message() << '\n';
        return 1;
    }

    const bool passed = testBmpDecode(directory) &&
                        testInvalidFile(directory) &&
                        testMissingFile(directory);
    std::filesystem::remove_all(directory, ec);
    if (!passed) {
        std::cerr << "Image loader tests failed.\n";
        return 1;
    }
    std::cout << "Image loader tests passed.\n";
    return 0;
}
