
#pragma once

#include "aige/platform/Window.hpp"

namespace aige {

class Editor {
public:
    bool initialize(Window& window);
    void beginFrame();
    void render();
    void shutdown();

private:
    bool initialized_{false};

    void drawMenuBar();
    void drawHierarchy();
    void drawInspector();
    void drawConsole();
};

}
