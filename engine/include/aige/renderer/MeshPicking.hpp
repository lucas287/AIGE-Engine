#pragma once

#include <glm/vec3.hpp>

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

} // namespace aige
