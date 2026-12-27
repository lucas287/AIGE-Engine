#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace aige {

struct ApprovedPlanAction {
    std::string type;
    std::string target;
    std::string name;
    std::string scriptPath;
    std::filesystem::path stagedScriptFile;
    std::filesystem::path scriptBackupFile;
    glm::vec3 position{};
    glm::vec3 rotation{};
    glm::vec3 scale{1.0f};
    bool hasPosition{false};
    bool hasRotation{false};
    bool hasScale{false};
    std::string terrainTarget;
    bool hasTerrainFootprint{false};
    bool autoTerrainPlacement{false};
    float placementSearchRadius{4.0f};
    float placementGridSpacing{1.0f};
    float placementClearance{0.0f};
    std::uint32_t placementCandidateBudget{256};
    float terrainFootprintHalfWidth{0.0f};
    float terrainFootprintHalfDepth{0.0f};
    float terrainMaxSlopeDegrees{0.0f};
    float terrainMaxHeightVariation{0.0f};
    glm::vec3 baseColor{0.8f};
    float roughness{0.5f};
    float metallic{0.0f};
    float fovDegrees{60.0f};
    float nearPlane{0.1f};
    float farPlane{1000.0f};
    bool primaryCamera{false};
    glm::vec3 lightColor{1.0f};
    float lightIntensity{1.0f};
    bool interactableEnabled{true};
    std::string interactablePrompt{"Interact"};
    float interactableMaxDistance{3.0f};
    float healthCurrent{100.0f};
    float healthMaximum{100.0f};
    glm::vec3 physicsHalfExtents{0.5f};
    float physicsMass{1.0f};
    float physicsRestitution{0.0f};
    bool physicsUseGravity{true};
    bool physicsIsStatic{false};
    std::uint32_t terrainWidth{65};
    std::uint32_t terrainDepth{65};
    std::uint32_t terrainSeed{1337};
    std::uint32_t terrainOctaves{4};
    float terrainCellSize{1.0f};
    float terrainAmplitude{4.0f};
    float terrainFrequency{0.08f};
};

// Parses and validates action syntax and value ranges. Filesystem existence,
// staged-script integrity, and Lua source validation remain editor responsibilities.
bool parseApprovedPlanAction(
    const std::vector<std::string>& fields,
    bool allowCreateScene,
    ApprovedPlanAction& action,
    std::string& error
);

} // namespace aige
