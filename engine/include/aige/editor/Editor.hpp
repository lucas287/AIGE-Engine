#pragma once

#include "aige/platform/Window.hpp"
#include "aige/assets/AssetRegistry.hpp"
#include "aige/scene/Scene.hpp"
#include "aige/project/Project.hpp"
#include "aige/project/RecentProjects.hpp"
#include "aige/physics/PhysicsWorld.hpp"
#include "aige/scripting/ScriptSystem.hpp"
#include <mutex>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <future>

namespace aige {

class Editor {
public:
    bool initialize(Window& window);
    void beginFrame();
    void render(Scene& scene);
    bool openProjectFromPath(Scene& scene, const std::string& path);
    bool loadPendingAiTask(const std::string& taskId);
    void processApprovedAiPlan(Scene& scene);
    void updatePhysics(Scene& scene, float deltaSeconds);
    void updateScripts(Scene& scene, float deltaSeconds);
    void stopPlayMode(Scene& scene);
    void processInputEvent(const SDL_Event& event, Scene& scene);
    bool consumeFocusRequest() { const bool requested = focusRequest_; focusRequest_ = false; return requested; }
    bool consumeFocusAllRequest() { const bool requested = focusAllRequest_; focusAllRequest_ = false; return requested; }
    void setSelectedEntity(EntityId id) { selectedEntity_ = id; }
    void recordUndo(Scene& scene) { pushUndo(scene); }
    void markSceneDirty() { sceneDirty_ = true; }
    bool handleCloseRequest();
    bool handleCloseRequest(Scene& scene);
    bool shouldClose() const { return closeRequested_; }
    EntityId selectedEntity() const { return selectedEntity_; }
    int transformMode() const { return transformMode_; }
    bool playModeEnabled() const { return playModeEnabled_; }
    const std::string& statusMessage() const { return statusMessage_; }
    std::string assetDirectory() const { return hasProject_ ? currentProject_.assetsPath().string() : std::string{}; }
    std::string projectDirectory() const { return hasProject_ ? currentProject_.rootPath().string() : std::string{}; }
    void shutdown();

private:
    enum class DialogAction {
        None,
        OpenScene,
        SaveScene,
        OpenProject,
        ImportAsset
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
    PhysicsWorld physicsWorld_;
    ScriptSystem scriptSystem_;
    bool playModeEnabled_{false};
    bool physicsSimulationEnabled_{false};
    bool physicsSimulationBeforePlay_{false};
    bool sceneDirtyBeforePlay_{false};
    EntityId selectedEntityBeforePlay_{InvalidEntity};
    std::optional<SceneSnapshot> playModeSnapshot_;
    bool focusRequest_{false};
    bool focusAllRequest_{false};
    SDL_Window* nativeWindow_{nullptr};
    EntityId selectedEntity_{InvalidEntity};
    char hierarchyFilter_[128]{};
    char assetFilter_[128]{};
    int assetTypeFilter_{0}; // 0 = todos; demais valores correspondem a AssetType + 1
    bool focusHierarchyFilter_{false};
    bool focusSelectedName_{false};
    int transformMode_{0}; // 0 = mover, 1 = rotacionar, 2 = escala
    std::string statusMessage_{"AIGE Engine iniciada."};
    std::string currentScenePath_;
    Project currentProject_;
    RecentProjects recentProjects_;
    std::string recentProjectsFile_;
    bool hasProject_{false};
    bool assetsRefreshRequested_{true};
    std::vector<AssetEntry> assetEntries_;
    std::string selectedAssetPath_;
    std::string selectedTexturePath_;
    std::string selectedScriptPath_;
    MaterialComponent materialClipboard_{};
    bool hasMaterialClipboard_{false};
    int terrainWidth_{65};
    int terrainDepth_{65};
    int terrainSeed_{1337};
    int terrainOctaves_{4};
    float terrainCellSize_{1.0f};
    float terrainAmplitude_{4.0f};
    float terrainFrequency_{0.08f};
    bool aiPanelOpen_{true};
    int aiProvider_{0}; // 0 = OpenAI, 1 = Ollama local, 2 = Gemini, 3 = mock
    char aiInstruction_[4096]{};
    std::future<std::string> aiJob_;
    std::string aiTaskId_;
    std::string aiPlanPreview_;
    std::string aiJobStatus_;
    int aiJobKind_{0};
    bool aiPlanApproved_{false};
    bool aiNextBatchReady_{false};
    std::string aiRepairId_;
    std::string aiRepairPreview_;
    std::string aiRepairStatus_;
    bool aiRepairApproved_{false};
    std::string aiRepairHistoryPreview_;
    std::string aiProjectCheckPreview_;
    bool aiProjectCheckFailed_{false};
    bool createProjectPopupRequested_{false};
    bool projectSettingsPopupRequested_{false};
    char projectSettingsName_[128]{};
    char projectSettingsScene_[512]{};
    char newProjectName_[128]{"Meu Jogo"};
    char newProjectLocation_[512]{"C:/AIGEProjects"};
    bool pendingOpenIsProject_{false};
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
    void requestOpenProjectDialog();
    void requestImportAssetDialog();
    bool createProjectFromForm(Scene& scene);
    void processFileDialogResult(Scene& scene);
    bool saveSceneToPath(Scene& scene, const std::string& path);
    bool loadSceneFromPath(Scene& scene, const std::string& path);

    void pushUndo(Scene& scene);
    void pushUndo(Scene& scene, EntityId entity, const Transform& previousTransform);
    void pushUndo(Scene& scene, EntityId entity, const CameraComponent& previousCamera);
    void pushUndo(Scene& scene, EntityId entity, const DirectionalLightComponent& previousLight);
    void undo(Scene& scene);
    void redo(Scene& scene);

    bool startPlayMode(Scene& scene);
    void drawMenuBar(Scene& scene);
    void drawProjectDialog(Scene& scene);
    void drawProjectSettingsDialog();
    void duplicateSelectedEntity(Scene& scene);
    void drawHierarchy(Scene& scene);
    void drawInspector(Scene& scene);
    void drawConsole();
    void drawAiPanel();
    void drawAssetsPanel(Scene& scene);
};

}
