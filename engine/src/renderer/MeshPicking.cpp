#include "aige/renderer/MeshPicking.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <limits>

namespace aige {

bool intersectRayTriangle(
    const glm::vec3& origin,
    const glm::vec3& direction,
    const glm::vec3& a,
    const glm::vec3& b,
    const glm::vec3& c,
    float& distance
) {
    constexpr float epsilon = 0.000001f;
    const glm::vec3 edge1 = b - a;
    const glm::vec3 edge2 = c - a;
    const glm::vec3 p = glm::cross(direction, edge2);
    const float determinant = glm::dot(edge1, p);

    if (std::abs(determinant) < epsilon) return false;

    const float inverseDeterminant = 1.0f / determinant;
    const glm::vec3 fromA = origin - a;
    const float u = glm::dot(fromA, p) * inverseDeterminant;
    if (u < 0.0f || u > 1.0f) return false;

    const glm::vec3 q = glm::cross(fromA, edge1);
    const float v = glm::dot(direction, q) * inverseDeterminant;
    if (v < 0.0f || u + v > 1.0f) return false;

    const float t = glm::dot(edge2, q) * inverseDeterminant;
    if (t < 0.0f || !std::isfinite(t)) return false;

    distance = t;
    return true;
}

bool intersectRayMesh(
    const glm::vec3& origin,
    const glm::vec3& direction,
    const std::vector<glm::vec3>& positions,
    const std::vector<std::uint32_t>& indices,
    float& distance
) {
    float closest = std::numeric_limits<float>::max();
    bool found = false;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const std::uint32_t ia = indices[i];
        const std::uint32_t ib = indices[i + 1];
        const std::uint32_t ic = indices[i + 2];
        if (ia >= positions.size() || ib >= positions.size() || ic >= positions.size()) continue;

        float candidate = 0.0f;
        if (intersectRayTriangle(origin, direction,
                                 positions[ia], positions[ib], positions[ic], candidate) &&
            candidate < closest) {
            closest = candidate;
            found = true;
        }
    }
    if (found) distance = closest;
    return found;
}

} // namespace aige
