#pragma once
#include "aige/math/Transform.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace aige {
struct NameComponent { std::string value{"Entity"}; };
struct TransformComponent { Transform value{}; };
struct MeshComponent { std::string assetId; bool visible{true}; };
struct MaterialComponent {
    glm::vec3 baseColor{0.8f, 0.8f, 0.8f};
    float roughness{0.5f};
    float metallic{0.0f};
    std::string texturePath;
};
struct BoxColliderComponent {
    glm::vec3 halfExtents{0.5f};
};
struct RigidBodyComponent {
    float mass{1.0f};
    float restitution{0.0f};
    glm::vec3 velocity{0.0f};
    bool useGravity{true};
    bool isStatic{false};
};
enum class RampAxis { X, Z };
struct PhysicsComponent {
    BoxColliderComponent collider{};
    RigidBodyComponent body{};
    bool isRamp{false};
    RampAxis rampRiseAxis{RampAxis::X};
    bool rampRisesTowardPositive{true};
};
struct ScriptComponent {
    std::string assetPath;
    bool enabled{true};
};
struct CameraComponent {
    float verticalFovDegrees{60.0f};
    float nearPlane{0.1f};
    float farPlane{1000.0f};
    bool primary{false};
};
struct DirectionalLightComponent {
    glm::vec3 color{1.0f};
    float intensity{1.0f};
};
struct InteractableComponent {
    bool enabled{true};
    std::string prompt{"Interact"};
    float maxDistance{3.0f};
};
struct TerrainComponent {
    std::uint32_t width{0};
    std::uint32_t depth{0};
    float cellSize{1.0f};
    glm::vec2 origin{0.0f};
    std::vector<float> samples;
};
struct InventoryStack { std::string itemId; std::uint32_t quantity{0}; };
struct InventoryComponent { std::vector<InventoryStack> stacks; };
struct HealthComponent { float current{100.0f}; float maximum{100.0f}; };
}
