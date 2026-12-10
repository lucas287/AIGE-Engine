#define STB_IMAGE_IMPLEMENTATION
#define STBI_MAX_DIMENSIONS 16384
#include "stb_image.h"

#include "aige/assets/ImageLoader.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <system_error>
#include <utility>

namespace aige {
namespace {

constexpr std::uint64_t MaxImagePixels = 64ull * 1024ull * 1024ull;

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

bool ImageLoader::load(
    const std::filesystem::path& file,
    ImageData& output,
    std::string* error
) {
    if (file.empty()) {
        setError(error, "Image path is empty.");
        return false;
    }

    const std::string extension = lowerExtension(file);
    if (extension == ".hdr") {
        setError(error, "HDR textures are not supported by the RGBA8 loader yet.");
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::is_regular_file(
            std::filesystem::symlink_status(file, ec)) || ec) {
        setError(error, "Image file does not exist or is not a regular file.");
        return false;
    }

    int width = 0;
    int height = 0;
    int sourceChannels = 0;
    const std::string nativePath = file.string();
    stbi_uc* decoded = stbi_load(
        nativePath.c_str(), &width, &height, &sourceChannels, STBI_rgb_alpha
    );
    if (!decoded) {
        const char* reason = stbi_failure_reason();
        setError(error, std::string("Could not decode image") +
            (reason ? ": " + std::string(reason) : "."));
        return false;
    }

    const auto releaseDecoded = [&decoded]() {
        if (decoded) stbi_image_free(decoded);
    };

    if (width <= 0 || height <= 0 ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) >
            MaxImagePixels) {
        releaseDecoded();
        setError(error, "Image dimensions exceed the supported limits.");
        return false;
    }

    const std::size_t rowBytes = static_cast<std::size_t>(width) * 4u;
    const std::size_t totalBytes = rowBytes * static_cast<std::size_t>(height);
    if (rowBytes > std::numeric_limits<std::size_t>::max() /
                       static_cast<std::size_t>(height) ||
        totalBytes != static_cast<std::size_t>(width) *
                          static_cast<std::size_t>(height) * 4u) {
        releaseDecoded();
        setError(error, "Image byte size overflow.");
        return false;
    }

    ImageData loaded;
    loaded.width = width;
    loaded.height = height;
    loaded.channels = 4;
    loaded.pixels.resize(totalBytes);

    // stb_image returns top-down rows; OpenGL texture coordinates use bottom-left.
    for (int y = 0; y < height; ++y) {
        const auto* source = decoded +
            static_cast<std::size_t>(height - 1 - y) * rowBytes;
        auto* destination = loaded.pixels.data() +
            static_cast<std::size_t>(y) * rowBytes;
        std::copy_n(source, rowBytes, destination);
    }

    releaseDecoded();
    output = std::move(loaded);
    if (error) error->clear();
    return true;
}

} // namespace aige
