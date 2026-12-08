#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace aige {
struct Camera {
    glm::vec3 position{0.0f, 2.0f, 5.0f};
    glm::vec3 target{0.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float verticalFovDegrees{60.0f};
    float nearPlane{0.1f};
    float farPlane{1000.0f};

    glm::mat4 view() const { return glm::lookAt(position, target, up); }
    glm::mat4 projection(float aspect) const {
        return glm::perspective(glm::radians(verticalFovDegrees), aspect, nearPlane, farPlane);
    }
};
}
