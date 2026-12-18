#include "aige/terrain/Heightfield.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace aige {
namespace {

bool finite(float value) { return std::isfinite(value); }

float smooth(float value) {
    return value * value * (3.0f - 2.0f * value);
}

std::uint32_t hashGrid(std::int32_t x, std::int32_t z, std::uint32_t seed) {
    std::uint32_t value = seed;
    value ^= static_cast<std::uint32_t>(x) * 0x8da6b343u;
    value ^= static_cast<std::uint32_t>(z) * 0xd8163841u;
    value ^= value >> 13;
    value *= 0x85ebca6bu;
    value ^= value >> 16;
    value *= 0xc2b2ae35u;
    value ^= value >> 16;
    return value;
}

float latticeValue(std::int32_t x, std::int32_t z, std::uint32_t seed) {
    constexpr float inverse = 1.0f / 2147483647.5f;
    const std::uint32_t bits = hashGrid(x, z, seed);
    return static_cast<float>(bits) * inverse - 1.0f;
}

float valueNoise(float x, float z, std::uint32_t seed) {
    const auto x0 = static_cast<std::int32_t>(std::floor(x));
    const auto z0 = static_cast<std::int32_t>(std::floor(z));
    const float tx = smooth(x - static_cast<float>(x0));
    const float tz = smooth(z - static_cast<float>(z0));
    const float a = latticeValue(x0, z0, seed);
    const float b = latticeValue(x0 + 1, z0, seed);
    const float c = latticeValue(x0, z0 + 1, seed);
    const float d = latticeValue(x0 + 1, z0 + 1, seed);
    const float top = a + (b - a) * tx;
    const float bottom = c + (d - c) * tx;
    return top + (bottom - top) * tz;
}

} // namespace

bool Heightfield::generate(std::uint32_t width, std::uint32_t depth,
                           float cellSize, glm::vec2 origin,
                           std::uint32_t seed, float amplitude,
                           float frequency, std::uint32_t octaves,
                           Heightfield& output) {
    const std::uint64_t count = static_cast<std::uint64_t>(width) * depth;
    if (width < 2 || depth < 2 || width > MaxDimension || depth > MaxDimension ||
        count > MaxSamples || !finite(cellSize) || cellSize <= 0.0f ||
        !finite(origin.x) || !finite(origin.y) || !finite(amplitude) ||
        amplitude < 0.0f || amplitude > 100000.0f ||
        !finite(frequency) || frequency <= 0.0f || frequency > 1.0f ||
        !finite(origin.x + static_cast<float>(width - 1) * cellSize) ||
        !finite(origin.y + static_cast<float>(depth - 1) * cellSize) ||
        octaves < 1 || octaves > 8) {
        return false;
    }

    Heightfield generated;
    generated.width_ = width;
    generated.depth_ = depth;
    generated.cellSize_ = cellSize;
    generated.origin_ = origin;
    generated.samples_.resize(static_cast<std::size_t>(count));

    for (std::uint32_t z = 0; z < depth; ++z) {
        for (std::uint32_t x = 0; x < width; ++x) {
            float total = 0.0f;
            float weight = 1.0f;
            float weightSum = 0.0f;
            float octaveFrequency = frequency;
            for (std::uint32_t octave = 0; octave < octaves; ++octave) {
                const float noise = valueNoise(
                    static_cast<float>(x) * octaveFrequency,
                    static_cast<float>(z) * octaveFrequency,
                    seed + octave * 0x9e3779b9u);
                total += noise * weight;
                weightSum += weight;
                weight *= 0.5f;
                octaveFrequency *= 2.0f;
            }
            generated.samples_[static_cast<std::size_t>(z) * width + x] =
                amplitude * (total / weightSum);
        }
    }

    output = std::move(generated);
    return true;
}

bool Heightfield::fromSamples(std::uint32_t width, std::uint32_t depth,
                              float cellSize, glm::vec2 origin,
                              std::vector<float> samples,
                              Heightfield& output) {
    const std::uint64_t count = static_cast<std::uint64_t>(width) * depth;
    if (width < 2 || depth < 2 || width > MaxDimension || depth > MaxDimension ||
        count > MaxSamples || samples.size() != count ||
        !finite(cellSize) || cellSize <= 0.0f ||
        !finite(origin.x) || !finite(origin.y) ||
        !finite(origin.x + static_cast<float>(width - 1) * cellSize) ||
        !finite(origin.y + static_cast<float>(depth - 1) * cellSize) ||
        !std::all_of(samples.begin(), samples.end(), finite)) {
        return false;
    }

    Heightfield loaded;
    loaded.width_ = width;
    loaded.depth_ = depth;
    loaded.cellSize_ = cellSize;
    loaded.origin_ = origin;
    loaded.samples_ = std::move(samples);
    output = std::move(loaded);
    return true;
}

bool Heightfield::valid() const {
    const std::uint64_t count = static_cast<std::uint64_t>(width_) * depth_;
    return width_ >= 2 && depth_ >= 2 &&
           width_ <= MaxDimension && depth_ <= MaxDimension &&
           count <= MaxSamples && samples_.size() == count &&
           finite(cellSize_) && cellSize_ > 0.0f &&
           finite(origin_.x) && finite(origin_.y) &&
           finite(origin_.x + static_cast<float>(width_ - 1) * cellSize_) &&
           finite(origin_.y + static_cast<float>(depth_ - 1) * cellSize_) &&
           std::all_of(samples_.begin(), samples_.end(), finite);
}

bool Heightfield::sampleHeight(float worldX, float worldZ, float& height) const {
    if (!valid() || !finite(worldX) || !finite(worldZ)) return false;
    const float gridX = (worldX - origin_.x) / cellSize_;
    const float gridZ = (worldZ - origin_.y) / cellSize_;
    const float maxX = static_cast<float>(width_ - 1);
    const float maxZ = static_cast<float>(depth_ - 1);
    if (gridX < 0.0f || gridZ < 0.0f || gridX > maxX || gridZ > maxZ)
        return false;

    const std::uint32_t x = std::min(
        static_cast<std::uint32_t>(std::floor(gridX)), width_ - 2);
    const std::uint32_t z = std::min(
        static_cast<std::uint32_t>(std::floor(gridZ)), depth_ - 2);
    const float tx = gridX - static_cast<float>(x);
    const float tz = gridZ - static_cast<float>(z);
    const auto at = [this](std::uint32_t sx, std::uint32_t sz) {
        return samples_[static_cast<std::size_t>(sz) * width_ + sx];
    };
    const float h00 = at(x, z);
    const float h10 = at(x + 1, z);
    const float h01 = at(x, z + 1);
    const float h11 = at(x + 1, z + 1);

    // Piecewise planar interpolation matching the mesh's v00-v11 diagonal.
    if (tx >= tz)
        height = h00 + (h10 - h00) * tx + (h11 - h10) * tz;
    else
        height = h00 + (h11 - h01) * tx + (h01 - h00) * tz;
    return finite(height);
}

bool Heightfield::analyzeFootprint(float centerX, float centerZ,
                                      float halfWidth, float halfDepth,
                                      HeightfieldFootprint& output) const {
    if (!valid() || !finite(centerX) || !finite(centerZ) ||
        !finite(halfWidth) || !finite(halfDepth) ||
        halfWidth <= 0.0f || halfDepth <= 0.0f) return false;

    const float minX = centerX - halfWidth;
    const float maxX = centerX + halfWidth;
    const float minZ = centerZ - halfDepth;
    const float maxZ = centerZ + halfDepth;
    float cornerHeight = 0.0f;
    if (!sampleHeight(minX, minZ, cornerHeight) ||
        !sampleHeight(maxX, minZ, cornerHeight) ||
        !sampleHeight(minX, maxZ, cornerHeight) ||
        !sampleHeight(maxX, maxZ, cornerHeight)) return false;

    HeightfieldFootprint result;
    result.minHeight = std::numeric_limits<float>::infinity();
    result.maxHeight = -std::numeric_limits<float>::infinity();
    const auto include = [&](float x, float z) {
        float height = 0.0f;
        if (!sampleHeight(x, z, height)) return false;
        result.minHeight = std::min(result.minHeight, height);
        result.maxHeight = std::max(result.maxHeight, height);
        ++result.sampleCount;
        return true;
    };

    // Include footprint corners, center and every terrain grid vertex inside it.
    if (!include(minX, minZ) || !include(maxX, minZ) ||
        !include(minX, maxZ) || !include(maxX, maxZ) ||
        !include(centerX, centerZ)) return false;
    for (std::uint32_t z = 0; z < depth_; ++z) {
        const float sampleZ = origin_.y + static_cast<float>(z) * cellSize_;
        if (sampleZ < minZ || sampleZ > maxZ) continue;
        for (std::uint32_t x = 0; x < width_; ++x) {
            const float sampleX = origin_.x + static_cast<float>(x) * cellSize_;
            if (sampleX < minX || sampleX > maxX) continue;
            if (!include(sampleX, sampleZ)) return false;
        }
    }

    // Compute the steepest triangle gradient for every cell intersecting the footprint.
    const std::uint32_t firstX = static_cast<std::uint32_t>(std::max(0.0f,
        std::floor((minX - origin_.x) / cellSize_)));
    const std::uint32_t firstZ = static_cast<std::uint32_t>(std::max(0.0f,
        std::floor((minZ - origin_.y) / cellSize_)));
    const std::uint32_t lastX = std::min(width_ - 2, static_cast<std::uint32_t>(
        std::max(0.0f, std::floor((maxX - origin_.x) / cellSize_))));
    const std::uint32_t lastZ = std::min(depth_ - 2, static_cast<std::uint32_t>(
        std::max(0.0f, std::floor((maxZ - origin_.y) / cellSize_))));
    const float inverseCell = 1.0f / cellSize_;
    const auto at = [this](std::uint32_t x, std::uint32_t z) {
        return samples_[static_cast<std::size_t>(z) * width_ + x];
    };
    for (std::uint32_t z = firstZ; z <= lastZ; ++z) {
        const float cellMinZ = origin_.y + static_cast<float>(z) * cellSize_;
        const float cellMaxZ = cellMinZ + cellSize_;
        if (cellMaxZ < minZ || cellMinZ > maxZ) continue;
        for (std::uint32_t x = firstX; x <= lastX; ++x) {
            const float cellMinX = origin_.x + static_cast<float>(x) * cellSize_;
            const float cellMaxX = cellMinX + cellSize_;
            if (cellMaxX < minX || cellMinX > maxX) continue;
            const float h00 = at(x, z), h10 = at(x + 1, z);
            const float h01 = at(x, z + 1), h11 = at(x + 1, z + 1);
            const float dx1 = (h10 - h00) * inverseCell;
            const float dz1 = (h11 - h10) * inverseCell;
            const float dx2 = (h11 - h01) * inverseCell;
            const float dz2 = (h01 - h00) * inverseCell;
            const float slope1 = std::atan(std::sqrt(dx1 * dx1 + dz1 * dz1)) *
                                 57.29577951308232f;
            const float slope2 = std::atan(std::sqrt(dx2 * dx2 + dz2 * dz2)) *
                                 57.29577951308232f;
            result.maxSlopeDegrees = std::max(result.maxSlopeDegrees,
                                               std::max(slope1, slope2));
        }
    }
    if (result.sampleCount == 0 || !finite(result.minHeight) ||
        !finite(result.maxHeight) || !finite(result.maxSlopeDegrees)) return false;
    output = result;
    return true;
}

bool Heightfield::buildMesh(HeightfieldMesh& output) const {
    if (!valid()) return false;
    const std::uint64_t vertexCount = static_cast<std::uint64_t>(width_) * depth_;
    const std::uint64_t indexCount =
        static_cast<std::uint64_t>(width_ - 1) * (depth_ - 1) * 6;
    if (vertexCount > std::numeric_limits<std::uint32_t>::max() ||
        indexCount > std::numeric_limits<std::size_t>::max()) return false;

    HeightfieldMesh mesh;
    mesh.positions.reserve(static_cast<std::size_t>(vertexCount));
    mesh.normals.assign(static_cast<std::size_t>(vertexCount), glm::vec3(0.0f));
    mesh.indices.reserve(static_cast<std::size_t>(indexCount));

    for (std::uint32_t z = 0; z < depth_; ++z) {
        for (std::uint32_t x = 0; x < width_; ++x) {
            mesh.positions.emplace_back(
                origin_.x + static_cast<float>(x) * cellSize_,
                samples_[static_cast<std::size_t>(z) * width_ + x],
                origin_.y + static_cast<float>(z) * cellSize_);
        }
    }

    const auto index = [this](std::uint32_t x, std::uint32_t z) {
        return z * width_ + x;
    };
    const auto addTriangle = [&mesh](std::uint32_t a, std::uint32_t b,
                                     std::uint32_t c) {
        mesh.indices.push_back(a);
        mesh.indices.push_back(b);
        mesh.indices.push_back(c);
        const glm::vec3 normal = glm::cross(
            mesh.positions[b] - mesh.positions[a],
            mesh.positions[c] - mesh.positions[a]);
        mesh.normals[a] += normal;
        mesh.normals[b] += normal;
        mesh.normals[c] += normal;
    };

    for (std::uint32_t z = 0; z + 1 < depth_; ++z) {
        for (std::uint32_t x = 0; x + 1 < width_; ++x) {
            const auto v00 = index(x, z);
            const auto v10 = index(x + 1, z);
            const auto v01 = index(x, z + 1);
            const auto v11 = index(x + 1, z + 1);
            addTriangle(v00, v11, v10);
            addTriangle(v00, v01, v11);
        }
    }
    for (glm::vec3& normal : mesh.normals) {
        const float length = glm::length(normal);
        normal = length > 1.0e-8f ? normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
    }

    output = std::move(mesh);
    return true;
}

} // namespace aige
