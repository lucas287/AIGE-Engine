#pragma once

#include "aige/platform/Window.hpp"
#include "aige/scene/Scene.hpp"
#include <mutex>
#include <memory>
#include <string>
#include <vector>

namespace aige {

class Editor {
public:
    bool initialize(Window& window);
    void beginFrame();
    void render(Scene& scene);
    void setSelectedEntity(EntityId id) { selectedEntity_ = id; }
    void recordUndo(Scene& scene) { pushUndo(scene); }
    void markSceneDirty() { sceneDirty_ = true; }
    bool handleCloseRequest();
    bool shouldClose() const { return closeRequested_; }
    EntityId selectedEntity() const { return selectedEntity_; }
    int transformMode() const { return transformMode_; }
    void shutdown();

private:
    enum class DialogAction {
        None,
        OpenScene,
        SaveScene
    };

    struct DialogState {
        std::mutex mutex;
        DialogAction action{DialogAction::None};
        std::string path;
        std::string error;
        bool ready{false};
        bool failed{false};
    };

    std::shared_ptr<DialogState> dialogState_{std::make_shared<DialogState>()};
    bool initialized_{false};
    SDL_Window* nativeWindow_{nullptr};
    EntityId selectedEntity_{InvalidEntity};
    int transformMode_{0}; // 0 = mover, 1 = rotacionar, 2 = escala
    std::string statusMessage_{"AIGE Engine iniciada."};
    std::string currentScenePath_;
    bool sceneDirty_{false};
    bool confirmOpenDiscard_{false};
    bool closeConfirmationOpen_{false};
    bool closePopupRequested_{false};
    bool closeAfterSave_{false};
    bool closeRequested_{false};
    std::string pendingOpenPath_;
    std::vector<SceneSnapshot> undoHistory_;
    std::vector<SceneSnapshot> redoHistory_;

    static void SDLCALL onFileDialogResult(
        void* userdata,
        const char* const* filelist,
        int filter
    );
    void requestOpenSceneDialog();
    void requestSaveSceneDialog();
    void processFileDialogResult(Scene& scene);
    bool saveSceneToPath(Scene& scene, const std::string& path);
    bool loadSceneFromPath(Scene& scene, const std::string& path);

    void pushUndo(Scene& scene);
    void pushUndo(Scene& scene, EntityId entity, const Transform& previousTransform);
    void undo(Scene& scene);
    void redo(Scene& scene);

    void drawMenuBar(Scene& scene);
    void drawHierarchy(Scene& scene);
    void drawInspector(Scene& scene);
    void drawConsole();
};

}
