#pragma once
#include "aige/math/Transform.hpp"
#include <string>

namespace aige {
struct NameComponent { std::string value{"Entity"}; };
struct TransformComponent { Transform value{}; };
struct MeshComponent { std::string assetId; };
}
