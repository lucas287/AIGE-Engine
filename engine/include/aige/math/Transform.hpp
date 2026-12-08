#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace aige {
struct Transform {
    glm::vec3 position{0.0f};
    glm::vec3 rotationEuler{0.0f};
    glm::vec3 scale{1.0f};

    glm::mat4 matrix() const {
        glm::mat4 result{1.0f};
        result = glm::translate(result, position);
        result = glm::rotate(result, rotationEuler.z, {0, 0, 1});
        result = glm::rotate(result, rotationEuler.y, {0, 1, 0});
        result = glm::rotate(result, rotationEuler.x, {1, 0, 0});
        return glm::scale(result, scale);
    }
};
}
