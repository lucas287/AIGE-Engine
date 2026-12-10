#include "aige/renderer/MeshPicking.hpp"

#include <glm/glm.hpp>

#include <cmath>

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

} // namespace aige
