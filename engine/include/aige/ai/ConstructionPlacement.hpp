#pragma once

#include "aige/terrain/Heightfield.hpp"

#include <glm/glm.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace aige {

struct ConstructionPlacementObstacle {
    glm::vec3 center{0.0f};
    glm::vec3 halfExtents{0.5f};
    bool isStatic{true};
};

struct ConstructionPlacementRequest {
    // World-space anchor requested by the caller. Its Y value is a vertical
    // offset above the sampled terrain, not a forced world-space elevation.
    glm::vec3 requestedPosition{0.0f};
    // World-space translation of the terrain entity (X, Y, Z).
    glm::vec3 terrainWorldPosition{0.0f};
    float footprintHalfWidth{0.5f};
    float footprintHalfDepth{0.5f};
    float colliderHalfHeight{0.5f};
    float maximumSlopeDegrees{30.0f};
    float maximumHeightVariation{0.5f};
    float searchRadius{4.0f};
    float gridSpacing{1.0f};
    float clearanceMargin{0.0f};
    std::uint32_t candidateBudget{256};
};

struct ConstructionPlacementResult {
    bool success{false};
    glm::vec3 position{0.0f};
    std::uint32_t candidateIndex{0};
    glm::ivec2 gridOffset{0};
    float sampledTerrainHeight{0.0f};
    HeightfieldFootprint footprint{};
    float nearestStaticColliderDistance{0.0f};
    std::uint32_t candidatesTested{0};
    std::string reason;
};

// Pure, deterministic proposal-time search. It never mutates a Scene.
// Candidate order: requested point, then expanding square rings beginning at
// the north-west corner and walking clockwise. A budget is always enforced.
bool solveConstructionPlacement(
    const Heightfield& terrain,
    const std::vector<ConstructionPlacementObstacle>& obstacles,
    const ConstructionPlacementRequest& request,
    ConstructionPlacementResult& output);

} // namespace aige
