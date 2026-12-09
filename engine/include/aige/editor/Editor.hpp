#pragma once

#include "aige/platform/Window.hpp"
#include "aige/scene/Scene.hpp"

namespace aige {

class Editor {
public:
    bool initialize(Window& window);
    void beginFrame();
    void render(Scene& scene);
    void shutdown();

private:
    bool initialized_{false};
    EntityId selectedEntity_{InvalidEntity};

    void drawMenuBar();
    void drawHierarchy(Scene& scene);
    void drawInspector(Scene& scene);
    void drawConsole();
};

}
