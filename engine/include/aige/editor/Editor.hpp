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
    void shutdown();

private:
    bool initialized_{false};
    EntityId selectedEntity_{InvalidEntity};
    std::string statusMessage_{"AIGE Engine iniciada."};

    void drawMenuBar(Scene& scene);
    void drawHierarchy(Scene& scene);
    void drawInspector(Scene& scene);
    void drawConsole();
};

}
