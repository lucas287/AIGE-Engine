#pragma once
#include "aige/math/Transform.hpp"
#include <string>

namespace aige {
struct NameComponent { std::string value{"Entity"}; };
struct TransformComponent { Transform value{}; };
struct MeshComponent { std::string assetId; };
struct MaterialComponent {
    glm::vec3 baseColor{0.8f, 0.8f, 0.8f};
    float roughness{0.5f};
    float metallic{0.0f};
    std::string texturePath;
};
}
