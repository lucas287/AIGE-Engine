
#pragma once

#include <string>

namespace aige {

class Window;
class Scene;

class Renderer {
public:
    bool initialize(Window& window);
    void beginFrame(const Scene& scene);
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

    unsigned int gridVao_{0};
    unsigned int gridVbo_{0};
    int gridVertexCount_{0};

    int mvpLocation_{-1};


    bool initialized_{false};
};

}
