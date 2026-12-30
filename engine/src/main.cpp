
#include "aige/platform/Window.hpp"
#include "aige/renderer/Renderer.hpp"
#include "aige/scene/Scene.hpp"
#include "aige/scripting/LuaRuntime.hpp"
#include "aige/editor/Editor.hpp"
#include "aige/core/Log.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <string>

int main(int argc, char** argv) {
    std::string projectPath;
    std::string pendingTaskId;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index] ? argv[index] : "";
        if (argument == "--project" && index + 1 < argc) {
            projectPath = argv[++index] ? argv[index] : "";
        } else if (argument == "--task" && index + 1 < argc) {
            pendingTaskId = argv[++index] ? argv[index] : "";
        }
    }
    // Inicializa a janela
    aige::Window window;

    if (!window.create("AIGE - AI Game Engine", 1280, 720)) {
        return 1;
    }

    // Inicializa o renderizador 3D
    aige::Renderer renderer;

    if (!renderer.initialize(window)) {
        window.destroy();
        return 1;
    }

    // Cria a cena inicial
    aige::Scene scene;

    const auto cameraEntity = scene.createEntity("Main Camera");
    const auto cubeEntity = scene.createEntity("First Entity");
    if (cameraEntity != aige::InvalidEntity) {
        if (auto* transform = scene.transform(cameraEntity)) {
            transform->value.position = glm::vec3(0.0f, 2.0f, 6.0f);
            transform->value.rotationEuler = glm::vec3(glm::radians(-18.0f), 0.0f, 0.0f);
        }
        aige::CameraComponent camera{};
        camera.primary = true;
        scene.setCamera(cameraEntity, camera);
    }

    const auto lightEntity = scene.createEntity("Directional Light");
    if (lightEntity != aige::InvalidEntity) {
        if (auto* transform = scene.transform(lightEntity)) {
            transform->value.rotationEuler = glm::vec3(glm::radians(-48.0f),
                                                       glm::radians(32.0f), 0.0f);
        }
        aige::DirectionalLightComponent light{};
        light.color = glm::vec3(1.0f, 0.95f, 0.86f);
        light.intensity = 1.25f;
        scene.setDirectionalLight(lightEntity, light);
    }

    (void)cubeEntity;

    // Inicializa Lua
    aige::LuaRuntime lua;

    if (!lua.initialize()) {
        aige::log(
            aige::LogLevel::Warning,
            "Lua runtime unavailable."
        );
    }

    // Inicializa o editor visual
    aige::Editor editor;

    if (!editor.initialize(window)) {
        aige::log(
            aige::LogLevel::Error,
            "Could not initialize AIGE Editor."
        );

        renderer.shutdown();
        window.destroy();
        return 1;
    }

    // The Launcher can pass the selected project without replacing the native editor.
    if (argc >= 3 && std::string(argv[1]) == "--project") {
        if (!editor.openProjectFromPath(scene, argv[2])) {
            aige::log(
                aige::LogLevel::Warning,
                "Could not open the project passed by the Launcher."
            );
        }
    }

    if (!projectPath.empty() && !editor.openProjectFromPath(scene, projectPath)) {
        aige::log(aige::LogLevel::Warning, "The Launcher project could not be opened.");
    }
    if (!pendingTaskId.empty() && !editor.loadPendingAiTask(pendingTaskId)) {
        aige::log(aige::LogLevel::Warning, "The pending Launcher AI task could not be loaded for review.");
    }

    // Loop principal
    bool running = true;

    Uint64 previousTicks = SDL_GetPerformanceCounter();

    while (running) {
        renderer.setTransformMode(editor.transformMode());
        window.pollEvents(running, [&renderer, &scene, &editor](const SDL_Event& event) {
            editor.processInputEvent(event, scene);
            if (event.type == SDL_EVENT_QUIT) return editor.handleCloseRequest(scene);
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
                if (editor.playModeEnabled()) {
                    editor.stopPlayMode(scene);
                    return false;
                }
                return editor.handleCloseRequest(scene);
            }
            if (!editor.playModeEnabled()) renderer.processEvent(event, scene);
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                event.button.button == SDL_BUTTON_LEFT && renderer.isDraggingTransform()) {
                editor.recordUndo(scene);
            }
            if (renderer.consumeTransformChanged()) editor.markSceneDirty();
            return false;
        });
        if (editor.shouldClose()) running = false;

        const Uint64 currentTicks = SDL_GetPerformanceCounter();
        const float deltaSeconds = static_cast<float>(currentTicks - previousTicks) /
            static_cast<float>(SDL_GetPerformanceFrequency());
        previousTicks = currentTicks;
        if (!editor.playModeEnabled()) renderer.updateCamera(deltaSeconds);
        editor.updatePhysics(scene, deltaSeconds);
        editor.updateScripts(scene, deltaSeconds);

        renderer.setProjectDirectory(editor.projectDirectory());
        renderer.setAssetDirectory(editor.assetDirectory());
        renderer.beginFrame(scene, editor.playModeEnabled());

        editor.beginFrame();
        editor.setSelectedEntity(renderer.selectedEntity());
        editor.render(scene);
        renderer.setSelectedEntity(editor.selectedEntity());
        const bool focusAllRequested = editor.consumeFocusAllRequest();
        const bool focusSelectedRequested = editor.consumeFocusRequest();
        if (focusAllRequested) renderer.focusScene(scene);
        else if (focusSelectedRequested) renderer.focusSelectedEntity(scene);

        renderer.endFrame();
        if (editor.shouldClose()) running = false;

        window.swap();
    }

    // Finalização
    editor.shutdown();
    renderer.shutdown();
    window.destroy();

    return 0;
}
