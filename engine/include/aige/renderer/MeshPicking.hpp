#pragma once

#include <glm/vec3.hpp>

#include <cstdint>
#include <vector>

namespace aige {

// Tests a ray against one triangle. Direction need not be normalized.
// On success, distance is the ray parameter t (origin + direction * t).
bool intersectRayTriangle(
    const glm::vec3& origin,
    const glm::vec3& direction,
    const glm::vec3& a,
    const glm::vec3& b,
    const glm::vec3& c,
    float& distance
);

bool intersectRayMesh(
    const glm::vec3& origin,
    const glm::vec3& direction,
    const std::vector<glm::vec3>& positions,
    const std::vector<std::uint32_t>& indices,
    float& distance
);

} // namespace aige
