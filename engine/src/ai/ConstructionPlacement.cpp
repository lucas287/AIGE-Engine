#include "aige/ai/ConstructionPlacement.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace aige {
namespace {

bool finite(float value) { return std::isfinite(value); }

bool validRequest(const ConstructionPlacementRequest& r) {
    return finite(r.requestedPosition.x) && finite(r.requestedPosition.y) &&
        finite(r.requestedPosition.z) && finite(r.terrainWorldPosition.x) &&
        finite(r.terrainWorldPosition.y) && finite(r.terrainWorldPosition.z) &&
        std::abs(r.requestedPosition.x) <= 100000.0f &&
        std::abs(r.requestedPosition.y) <= 100000.0f &&
        std::abs(r.requestedPosition.z) <= 100000.0f &&
        std::abs(r.terrainWorldPosition.x) <= 100000.0f &&
        std::abs(r.terrainWorldPosition.y) <= 100000.0f &&
        std::abs(r.terrainWorldPosition.z) <= 100000.0f &&
        finite(r.footprintHalfWidth) && r.footprintHalfWidth > 0.0f && r.footprintHalfWidth <= 100000.0f &&
        finite(r.footprintHalfDepth) && r.footprintHalfDepth > 0.0f && r.footprintHalfDepth <= 100000.0f &&
        finite(r.colliderHalfHeight) && r.colliderHalfHeight > 0.0f && r.colliderHalfHeight <= 100000.0f &&
        finite(r.maximumSlopeDegrees) && r.maximumSlopeDegrees >= 0.0f &&
        r.maximumSlopeDegrees <= 90.0f &&
        finite(r.maximumHeightVariation) && r.maximumHeightVariation >= 0.0f &&
        finite(r.searchRadius) && r.searchRadius >= 0.0f &&
        r.searchRadius <= 10000.0f &&
        finite(r.gridSpacing) && r.gridSpacing > 0.0f &&
        finite(r.searchRadius / r.gridSpacing) &&
        r.searchRadius / r.gridSpacing <= 10000.0f &&
        r.gridSpacing <= 10000.0f &&
        finite(r.clearanceMargin) && r.clearanceMargin >= 0.0f &&
        r.clearanceMargin <= 1000.0f &&
        r.candidateBudget >= 1 && r.candidateBudget <= 4096;
}

bool validObstacle(const ConstructionPlacementObstacle& obstacle) {
    return finite(obstacle.center.x) && finite(obstacle.center.y) &&
        finite(obstacle.center.z) && finite(obstacle.halfExtents.x) &&
        finite(obstacle.halfExtents.y) && finite(obstacle.halfExtents.z) &&
        obstacle.halfExtents.x >= 0.0f && obstacle.halfExtents.x <= 100000.0f &&
        obstacle.halfExtents.y >= 0.0f && obstacle.halfExtents.y <= 100000.0f &&
        obstacle.halfExtents.z >= 0.0f && obstacle.halfExtents.z <= 100000.0f;
}

float aabbDistance(const glm::vec3& aCenter, const glm::vec3& aHalf,
                   const glm::vec3& bCenter, const glm::vec3& bHalf) {
    const glm::vec3 gap = glm::max(glm::abs(aCenter - bCenter) - aHalf - bHalf,
                                   glm::vec3(0.0f));
    return glm::length(gap);
}

bool overlaps(const glm::vec3& aCenter, const glm::vec3& aHalf,
              const glm::vec3& bCenter, const glm::vec3& bHalf) {
    const glm::vec3 delta = glm::abs(aCenter - bCenter);
    // Strict comparison intentionally permits boundary-touching footprints.
    return delta.x < aHalf.x + bHalf.x &&
           delta.y < aHalf.y + bHalf.y &&
           delta.z < aHalf.z + bHalf.z;
}

} // namespace

bool solveConstructionPlacement(
    const Heightfield& terrain,
    const std::vector<ConstructionPlacementObstacle>& obstacles,
    const ConstructionPlacementRequest& request,
    ConstructionPlacementResult& output) {
    ConstructionPlacementResult result;
    output = result;

    if (!terrain.valid() || !validRequest(request) ||
        !std::all_of(obstacles.begin(), obstacles.end(), validObstacle)) {
        result.reason = "invalid_input";
        output = std::move(result);
        return false;
    }

    const auto radiusCells = static_cast<std::uint32_t>(
        std::floor(request.searchRadius / request.gridSpacing));
    std::vector<glm::ivec2> candidates;
    candidates.reserve(static_cast<std::size_t>(request.candidateBudget) + 1);
    candidates.emplace_back(0, 0);

    const auto append = [&](int x, int z) {
        if (candidates.size() <= request.candidateBudget)
            candidates.emplace_back(x, z);
    };
    for (std::uint32_t ring = 1;
         ring <= radiusCells && candidates.size() <= request.candidateBudget;
         ++ring) {
        const int r = static_cast<int>(ring);
        for (int x = -r; x <= r && candidates.size() <= request.candidateBudget; ++x)
            append(x, -r);
        for (int z = -r + 1; z <= r && candidates.size() <= request.candidateBudget; ++z)
            append(r, z);
        for (int x = r - 1; x >= -r && candidates.size() <= request.candidateBudget; --x)
            append(x, r);
        for (int z = r - 1; z > -r && candidates.size() <= request.candidateBudget; --z)
            append(-r, z);
    }

    const bool budgetTruncated = candidates.size() > request.candidateBudget;
    if (budgetTruncated) candidates.resize(request.candidateBudget);

    bool sawTerrainBounds = false;
    bool sawSlopeFailure = false;
    bool sawHeightFailure = false;
    bool sawColliderFailure = false;
    float nearestOverall = std::numeric_limits<float>::infinity();

    for (std::size_t index = 0; index < candidates.size(); ++index) {
        const glm::ivec2 offset = candidates[index];
        const float worldX = request.requestedPosition.x +
                             static_cast<float>(offset.x) * request.gridSpacing;
        const float worldZ = request.requestedPosition.z +
                             static_cast<float>(offset.y) * request.gridSpacing;
        if (!finite(worldX) || !finite(worldZ)) {
            result.reason = "invalid_input";
            output = std::move(result);
            return false;
        }
        const float localX = worldX - request.terrainWorldPosition.x;
        const float localZ = worldZ - request.terrainWorldPosition.z;

        HeightfieldFootprint footprint;
        if (!terrain.analyzeFootprint(localX, localZ,
                request.footprintHalfWidth, request.footprintHalfDepth, footprint)) {
            sawTerrainBounds = true;
            ++result.candidatesTested;
            continue;
        }
        if (footprint.maxSlopeDegrees > request.maximumSlopeDegrees) {
            sawSlopeFailure = true;
            ++result.candidatesTested;
            continue;
        }
        if (footprint.maxHeight - footprint.minHeight >
            request.maximumHeightVariation) {
            sawHeightFailure = true;
            ++result.candidatesTested;
            continue;
        }

        float sampledHeight = 0.0f;
        if (!terrain.sampleHeight(localX, localZ, sampledHeight)) {
            sawTerrainBounds = true;
            ++result.candidatesTested;
            continue;
        }

        const float worldY = request.terrainWorldPosition.y + sampledHeight +
                             request.requestedPosition.y;
        if (!finite(worldY)) {
            result.reason = "invalid_input";
            output = std::move(result);
            return false;
        }
        const glm::vec3 candidatePosition(worldX, worldY, worldZ);
        const glm::vec3 candidateHalf(
            request.footprintHalfWidth + request.clearanceMargin,
            request.colliderHalfHeight + request.clearanceMargin,
            request.footprintHalfDepth + request.clearanceMargin);

        bool blocked = false;
        float nearest = std::numeric_limits<float>::infinity();
        for (const auto& obstacle : obstacles) {
            if (!obstacle.isStatic) continue;
            const float distance = aabbDistance(candidatePosition, candidateHalf,
                                                obstacle.center, obstacle.halfExtents);
            nearest = std::min(nearest, distance);
            if (overlaps(candidatePosition, candidateHalf,
                         obstacle.center, obstacle.halfExtents)) blocked = true;
        }
        nearestOverall = std::min(nearestOverall, nearest);
        ++result.candidatesTested;
        if (blocked) {
            sawColliderFailure = true;
            continue;
        }

        result.success = true;
        result.position = candidatePosition;
        result.candidateIndex = static_cast<std::uint32_t>(index);
        result.gridOffset = offset;
        result.sampledTerrainHeight = sampledHeight;
        result.footprint = footprint;
        result.nearestStaticColliderDistance = finite(nearest) ? nearest : -1.0f;
        result.reason.clear();
        output = std::move(result);
        return true;
    }

    if (budgetTruncated) result.reason = "candidate_budget_exhausted";
    else if (sawColliderFailure) result.reason = "static_collider_blocked";
    else if (sawHeightFailure) result.reason = "terrain_height_variation_exceeded";
    else if (sawSlopeFailure) result.reason = "terrain_slope_exceeded";
    else if (sawTerrainBounds) result.reason = "terrain_bounds_exhausted";
    else result.reason = "no_valid_candidate";
    result.nearestStaticColliderDistance =
        finite(nearestOverall) ? nearestOverall : -1.0f;
    output = std::move(result);
    return false;
}

} // namespace aige
