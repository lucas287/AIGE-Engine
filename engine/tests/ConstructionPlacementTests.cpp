#include "aige/ai/ConstructionPlacement.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {
int failures = 0;
void check(bool condition, const char* label) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << label << '\n';
    }
}
aige::Heightfield flatTerrain() {
    aige::Heightfield terrain;
    aige::Heightfield::fromSamples(11, 11, 1.0f, glm::vec2(-5.0f),
                                   std::vector<float>(121, 0.0f), terrain);
    return terrain;
}
aige::ConstructionPlacementRequest request() {
    aige::ConstructionPlacementRequest r;
    r.requestedPosition = glm::vec3(0.0f, 0.0f, 0.0f);
    r.footprintHalfWidth = 0.4f;
    r.footprintHalfDepth = 0.4f;
    r.colliderHalfHeight = 0.5f;
    r.maximumSlopeDegrees = 10.0f;
    r.maximumHeightVariation = 0.1f;
    r.searchRadius = 3.0f;
    r.gridSpacing = 1.0f;
    r.candidateBudget = 64;
    return r;
}
}

int main() {
    const auto terrain = flatTerrain();
    aige::ConstructionPlacementResult result;

    auto r = request();
    check(aige::solveConstructionPlacement(terrain, {}, r, result) &&
          result.position == r.requestedPosition && result.candidateIndex == 0,
          "keep requested position unchanged when already valid");

    aige::ConstructionPlacementObstacle blocker;
    blocker.center = glm::vec3(0.0f);
    blocker.halfExtents = glm::vec3(0.5f);
    check(aige::solveConstructionPlacement(terrain, {blocker}, r, result) &&
          result.candidateIndex == 1 && result.gridOffset == glm::ivec2(-1, -1),
          "continue to the first free candidate in stable clockwise order");

    auto bounded = request();
    bounded.requestedPosition.x = 5.0f;
    bounded.searchRadius = 0.0f;
    check(!aige::solveConstructionPlacement(terrain, {}, bounded, result) &&
          result.reason == "terrain_bounds_exhausted",
          "reject a footprint outside terrain bounds");

    aige::Heightfield steep;
    std::vector<float> slopeSamples(121);
    for (int z = 0; z < 11; ++z)
        for (int x = 0; x < 11; ++x)
            slopeSamples[static_cast<std::size_t>(z) * 11 + x] = static_cast<float>(x) * 2.0f;
    aige::Heightfield::fromSamples(11, 11, 1.0f, glm::vec2(-5.0f),
                                   std::move(slopeSamples), steep);
    auto steepRequest = request();
    steepRequest.searchRadius = 0.0f;
    check(!aige::solveConstructionPlacement(steep, {}, steepRequest, result) &&
          result.reason == "terrain_slope_exceeded",
          "reject terrain slopes above the configured maximum");

    aige::Heightfield uneven;
    std::vector<float> unevenSamples(121, 0.0f);
    unevenSamples[5 * 11 + 5] = 2.0f;
    aige::Heightfield::fromSamples(11, 11, 1.0f, glm::vec2(-5.0f),
                                   std::move(unevenSamples), uneven);
    auto unevenRequest = request();
    unevenRequest.searchRadius = 0.0f;
    unevenRequest.maximumSlopeDegrees = 90.0f;
    unevenRequest.maximumHeightVariation = 0.1f;
    check(!aige::solveConstructionPlacement(uneven, {}, unevenRequest, result) &&
          result.reason == "terrain_height_variation_exceeded",
          "reject excessive height variation across the footprint");

    auto noSpace = request();
    noSpace.searchRadius = 0.0f;
    aige::ConstructionPlacementObstacle largeBlocker;
    largeBlocker.center = glm::vec3(0.0f);
    largeBlocker.halfExtents = glm::vec3(10.0f);
    check(!aige::solveConstructionPlacement(terrain, {largeBlocker}, noSpace, result) &&
          result.reason == "static_collider_blocked",
          "report a stable failure when every candidate is blocked");

    aige::ConstructionPlacementObstacle dynamicBlocker = blocker;
    dynamicBlocker.isStatic = false;
    check(aige::solveConstructionPlacement(terrain, {dynamicBlocker}, noSpace, result),
          "ignore dynamic colliders during construction placement");

    aige::ConstructionPlacementObstacle touching;
    touching.center = glm::vec3(0.9f, 0.0f, 0.0f);
    touching.halfExtents = glm::vec3(0.5f);
    check(aige::solveConstructionPlacement(terrain, {touching}, noSpace, result),
          "allow strict boundary touching without clearance");

    auto clearance = noSpace;
    clearance.clearanceMargin = 0.2f;
    check(!aige::solveConstructionPlacement(terrain, {touching}, clearance, result) &&
          result.reason == "static_collider_blocked",
          "apply configurable clearance margin");

    auto limited = request();
    limited.candidateBudget = 1;
    check(!aige::solveConstructionPlacement(terrain, {blocker}, limited, result) &&
          result.reason == "candidate_budget_exhausted" &&
          result.candidatesTested == 1,
          "enforce candidate budget without searching unboundedly");

    aige::ConstructionPlacementResult repeated;
    const bool first = aige::solveConstructionPlacement(terrain, {blocker}, r, result);
    const bool second = aige::solveConstructionPlacement(terrain, {blocker}, r, repeated);
    check(first == second && result.position == repeated.position &&
          result.gridOffset == repeated.gridOffset &&
          result.candidateIndex == repeated.candidateIndex,
          "identical inputs produce identical placement results");

    auto invalid = request();
    invalid.gridSpacing = 0.0f;
    check(!aige::solveConstructionPlacement(terrain, {}, invalid, result) &&
          result.reason == "invalid_input",
          "reject invalid and non-finite search settings");

    if (failures) return 1;
    std::cout << "All construction placement solver tests passed.\n";
    return 0;
}
