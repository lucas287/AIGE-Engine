
#pragma once

#include <string>
#include <filesystem>
#include <cstdint>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <SDL3/SDL.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include "aige/core/Types.hpp"

namespace aige {

class Window;
class Scene;

class Renderer {
public:
    bool initialize(Window& window);
    void beginFrame(const Scene& scene, bool runtimeView = false);
    void processEvent(const SDL_Event& event, Scene& scene);
    EntityId selectedEntity() const { return selectedEntity_; }
    bool isDraggingTransform() const { return draggingAxis_ >= 0; }
    bool consumeTransformChanged() { const bool changed = transformChanged_; transformChanged_ = false; return changed; }
    void setSelectedEntity(EntityId id) { selectedEntity_ = id; }
    void setTransformMode(int mode) { transformMode_ = mode; }
    void updateCamera(float deltaSeconds);
    void focusSelectedEntity(const Scene& scene);
    void focusScene(const Scene& scene);
    void setAssetDirectory(const std::string& directory);
    void setProjectDirectory(const std::string& directory);
    void endFrame();
    void shutdown();

    const std::string& backendName() const {
        return backendName_;
    }

private:
    struct CpuMesh {
        std::vector<glm::vec3> positions;
        std::vector<std::uint32_t> indices;
    };

    struct GpuTexture {
        unsigned int id{0};
        int width{0};
        int height{0};
        std::filesystem::file_time_type lastWriteTime{};
    };

    struct GpuMesh {
        unsigned int vao{0};
        unsigned int vbo{0};
        unsigned int ebo{0};
        int indexCount{0};
        glm::vec3 boundsMin{0.0f};
        glm::vec3 boundsMax{0.0f};
        std::filesystem::file_time_type lastWriteTime{};
    };

    struct TerrainGpuMesh {
        GpuMesh mesh;
        std::uint32_t width{0};
        std::uint32_t depth{0};
        float cellSize{0.0f};
        glm::vec2 origin{0.0f};
        std::vector<float> samples;
    };

    bool loadMesh(const std::string& assetPath, GpuMesh& output);
    bool loadTerrain(EntityId id, const struct TerrainComponent& terrain, GpuMesh& output);
    bool loadTexture(const std::string& assetPath, unsigned int& output);
    void loadCameraSettings();
    void saveCameraSettings() const;

    std::string assetDirectory_;
    std::string projectDirectory_;
    std::unordered_map<std::string, GpuMesh> meshCache_;
    std::unordered_map<EntityId, TerrainGpuMesh> terrainMeshCache_;
    std::unordered_map<std::string, CpuMesh> cpuMeshCache_;
    std::unordered_map<std::string, std::filesystem::file_time_type> failedMeshLoads_;
    std::unordered_map<std::string, GpuTexture> textureCache_;
    std::unordered_map<std::string, std::filesystem::file_time_type> failedTextureLoads_;

    std::string backendName_{"OpenGL 3.3 Core"};

    unsigned int vao_{0};
    unsigned int vbo_{0};
    unsigned int ebo_{0};
    unsigned int shaderProgram_{0};

    unsigned int gridVao_{0};
    unsigned int gridVbo_{0};
    unsigned int rampVao_{0};
    unsigned int rampVbo_{0};
    int rampVertexCount_{0};
    unsigned int gizmoVao_{0};
    unsigned int gizmoVbo_{0};
    int gridVertexCount_{0};

    int mvpLocation_{-1};
    int selectedLocation_{-1};
    int normalMatrixLocation_{-1};
    int useLightingLocation_{-1};

    glm::vec3 cameraTarget_{0.0f, 0.0f, 0.0f};
    float cameraYaw_{0.5404f};
    float cameraPitch_{0.3303f};
    float cameraDistance_{6.1644f};
    float mouseDeltaX_{0.0f};
    float mouseDeltaY_{0.0f};
    bool rotatingCamera_{false};
    bool panningCamera_{false};
    EntityId selectedEntity_{InvalidEntity};
    int draggingAxis_{-1};
    bool transformChanged_{false};
    int transformMode_{0};
    glm::vec2 gizmoScreenAxis_{0.0f};
    glm::vec2 gizmoStartMouse_{0.0f};
    glm::vec3 gizmoStartPosition_{0.0f};
    glm::vec3 gizmoStartRotation_{0.0f};
    glm::vec3 gizmoStartScale_{1.0f};
    float gizmoWorldUnitsPerPixel_{0.01f};


    bool initialized_{false};
};

}
