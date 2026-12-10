#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace aige {

struct ImageData {
    int width{0};
    int height{0};
    int channels{4};
    // Pixels are tightly packed RGBA8, with the first row at the bottom.
    std::vector<std::uint8_t> pixels;
};

class ImageLoader {
public:
    // Loads PNG, JPEG, TGA, BMP and other formats supported by stb_image.
    // Decoded pixels are normalized to bottom-up RGBA8 for OpenGL.
    static bool load(
        const std::filesystem::path& file,
        ImageData& output,
        std::string* error = nullptr
    );
};

} // namespace aige
