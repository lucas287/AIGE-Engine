
#pragma once

#include <string>

namespace aige {

class Window;

class Renderer {
public:
    bool initialize(Window& window);
    void beginFrame();
    void endFrame();
    void shutdown();

    const std::string& backendName() const {
        return backendName_;
    }

private:
    std::string backendName_{"OpenGL 3.3 Core"};

    unsigned int vao_{0};
    unsigned int vbo_{0};
    unsigned int ebo_{0};
    unsigned int shaderProgram_{0};

    int mvpLocation_{-1};

    float rotationAngle_{0.0f};

    bool initialized_{false};
};

}
