#pragma once

#include "aige/platform/Window.hpp"
#include "aige/scene/Scene.hpp"
#include <string>

namespace aige {

class Editor {
public:
    bool initialize(Window& window);
    void beginFrame();
    void render(Scene& scene);
    void setSelectedEntity(EntityId id) { selectedEntity_ = id; }
    EntityId selectedEntity() const { return selectedEntity_; }
    int transformMode() const { return transformMode_; }
    void shutdown();

private:
    bool initialized_{false};
    EntityId selectedEntity_{InvalidEntity};
    int transformMode_{0}; // 0 = mover, 1 = rotacionar, 2 = escala
    std::string statusMessage_{"AIGE Engine iniciada."};

    void drawMenuBar(Scene& scene);
    void drawHierarchy(Scene& scene);
    void drawInspector(Scene& scene);
    void drawConsole();
};

}
