#pragma once

#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aige {

struct HeightfieldFootprint {
    float minHeight{0.0f};
    float maxHeight{0.0f};
    float maxSlopeDegrees{0.0f};
    std::size_t sampleCount{0};
};

struct HeightfieldMesh {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<std::uint32_t> indices;
};

// A bounded, deterministic heightfield. Samples are laid out row-major:
// index = z * width + x. The surface uses the v00-v11 diagonal in every cell.
class Heightfield {
public:
    static constexpr std::uint32_t MaxDimension = 1025;
    static constexpr std::uint64_t MaxSamples = 1'048'576;

    static bool generate(std::uint32_t width, std::uint32_t depth,
                         float cellSize, glm::vec2 origin,
                         std::uint32_t seed, float amplitude,
                         float frequency, std::uint32_t octaves,
                         Heightfield& output);

    static bool fromSamples(std::uint32_t width, std::uint32_t depth,
                            float cellSize, glm::vec2 origin,
                            std::vector<float> samples,
                            Heightfield& output);

    bool valid() const;
    std::uint32_t width() const { return width_; }
    std::uint32_t depth() const { return depth_; }
    float cellSize() const { return cellSize_; }
    glm::vec2 origin() const { return origin_; }
    const std::vector<float>& samples() const { return samples_; }

    // Returns false outside the finite terrain rectangle or for invalid input.
    bool sampleHeight(float worldX, float worldZ, float& height) const;
    // Analyze a world-space X/Z footprint in terrain-local coordinates.
    // Returns false when any part lies outside the finite heightfield.
    bool analyzeFootprint(float centerX, float centerZ, float halfWidth,
                          float halfDepth, HeightfieldFootprint& output) const;
    bool buildMesh(HeightfieldMesh& output) const;

private:
    std::uint32_t width_{0};
    std::uint32_t depth_{0};
    float cellSize_{0.0f};
    glm::vec2 origin_{0.0f};
    std::vector<float> samples_;
};

} // namespace aige
