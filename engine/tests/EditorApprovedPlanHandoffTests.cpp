#include "aige/ai/ApprovedPlanProtocol.hpp"
#include "aige/editor/Editor.hpp"
#include "aige/project/Project.hpp"
#include "imgui.h"
#include "imgui_impl_opengl3.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <cmath>

namespace {
int failures = 0;

void check(bool condition, const char* message) {
    if (condition) std::cout << "[PASS] " << message << '\n';
    else {
        std::cerr << "[FAIL] " << message << '\n';
        ++failures;
    }
}

bool writeFile(const std::filesystem::path& path, const std::string& contents) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    std::ofstream output(path, std::ios::binary);
    if (!output) return false;
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    return output.good();
}

bool hasOpenGL33EntryPoints() {
    // These are core OpenGL entry points required by the ImGui 3.x backend.
    // Headless hosted Windows runners may create an SDL window/context but
    // expose only the legacy system OpenGL implementation.
    return SDL_GL_GetProcAddress("glCreateShader") != nullptr &&
           SDL_GL_GetProcAddress("glGenVertexArrays") != nullptr &&
           SDL_GL_GetProcAddress("glBindVertexArray") != nullptr &&
           SDL_GL_GetProcAddress("glCreateProgram") != nullptr;
}
}

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    using namespace aige;

    const bool headlessFixture =
        argc == 2 && std::string(argv[1]) == "--headless-fixture";
    const bool externalProject = argc == 2 && !headlessFixture;
    if (argc > 2) {
        std::cerr << "Usage: aige_editor_approved_plan_handoff_tests [existing-project-root|--headless-fixture]\n";
        return 2;
    }
    const fs::path root = externalProject
        ? fs::path(argv[1])
        : fs::temp_directory_path() /
            (headlessFixture ? "AIGE_HeadlessEditorApprovedPlanHandoff"
                             : "AIGE_EditorApprovedPlanHandoff");
    struct TemporaryProjectCleanup {
        fs::path path;
        bool enabled;
        ~TemporaryProjectCleanup() {
            if (enabled) {
                std::error_code cleanupError;
                fs::remove_all(path, cleanupError);
            }
        }
    } cleanup{root, headlessFixture};
    std::error_code error;
    if (!externalProject) {
        fs::remove_all(root, error);
        error.clear();
    }

    if (externalProject) {
        check(fs::is_directory(root / ".aige" / "ai") &&
              fs::is_regular_file(root / ".aige" / "ai" / "approved.plan"),
              "external project contains the exact approved AI handoff");
    } else {
        Project project;
        std::string projectError;
        check(Project::create(root, "EditorHandoff", project, &projectError),
              "create a real project for the editor handoff test");
    }

    if (headlessFixture) {
        const std::string fixtureTaskId =
            "task-0123456789abcdef0123456789abcdef";
        const std::string fixturePlan =
            "AIGE_APPROVED_PLAN_V1\n" +
            fixtureTaskId + "\n" +
            "3\n" +
            "CREATE_SCENE\tGeneratedWorld\n" +
            "CREATE_ENTITY\tPlayer\n" +
            "SET_TRANSFORM\tPlayer\t2.0\t3.0\t4.0\t\t\t\t1.0\t1.0\t1.0\n";
        check(writeFile(root / ".aige" / "ai" / "approved.plan", fixturePlan),
              "write a headless fixture into the real Editor AI queue");
    }

    // Both the live-provider path and the CI fixture use the production Editor
    // queue consumer directly, without requiring an OpenGL driver.
    if (externalProject || headlessFixture) {
        Scene scene;
        Editor editor;
        const bool projectOpened = editor.openProjectFromPath(scene, root.string());
        check(projectOpened,
              "open the live provider project through the production Editor path");
        if (!projectOpened) return 1;
        const fs::path approvedPath = root / ".aige" / "ai" / "approved.plan";
        const fs::path processingPath = root / ".aige" / "ai" / "approved.plan.processing";
        const fs::path receiptPath = root / ".aige" / "ai" / "last_result.txt";
        std::ifstream planInput(approvedPath, std::ios::binary);
        std::string taskId;
        std::size_t actionCount = 0;
        std::string planError;
        const bool validHandoff =
            readApprovedPlanHeader(planInput, taskId, actionCount, planError);
        check(validHandoff,
              "read and validate the exact real-provider task identity from approved.plan");
        // Windows cannot atomically rename a file while this test still holds
        // its read handle open; release it before the production queue claim.
        planInput.close();
        if (!validHandoff) {
            std::cerr << "[ERROR] Invalid approved.plan header: " << planError << '\n';
            return 1;
        }
        editor.processApprovedAiPlan(scene);
        std::cout << "[EDITOR STATUS] " << editor.statusMessage() << '\n';
        std::cout << "[HANDOFF STATE] approved=" << fs::exists(approvedPath)
                  << " processing=" << fs::exists(processingPath)
                  << " receipt=" << fs::exists(receiptPath) << '\n';

        EntityId player = InvalidEntity;
        for (const EntityId id : scene.entities()) {
            const NameComponent* name = scene.name(id);
            if (name && name->value == "Player") {
                player = id;
                break;
            }
        }
        const TransformComponent* transform =
            player == InvalidEntity ? nullptr : scene.transform(player);
        check(player != InvalidEntity && transform != nullptr,
              "production Editor consumes the real AI plan and creates Player");
        check(transform && std::isfinite(transform->value.position.x) &&
              std::isfinite(transform->value.position.y) &&
              std::isfinite(transform->value.position.z),
              "real AI Player transform contains finite coordinates");

        Project reopenedProject;
        std::string projectReloadError;
        const bool projectReloaded = Project::open(root, reopenedProject, &projectReloadError);
        const fs::path configuredStartupScene = projectReloaded
            ? root / reopenedProject.defaultScene() : fs::path{};
        check(projectReloaded && fs::is_regular_file(configuredStartupScene),
              "Editor leaves an existing, persisted project startup scene");

        Scene reopenedScene;
        const bool sceneLoaded = projectReloaded &&
            reopenedScene.loadFromFile(configuredStartupScene.string());
        bool playerPersisted = false;
        if (sceneLoaded) {
            for (const EntityId id : reopenedScene.entities()) {
                const NameComponent* name = reopenedScene.name(id);
                if (name && name->value == "Player") {
                    playerPersisted = reopenedScene.transform(id) != nullptr;
                    break;
                }
            }
        }
        check(playerPersisted, "real AI-generated Player persists after scene reload");

        std::ifstream receiptInput(receiptPath, std::ios::binary);
        const std::string receipt{
            std::istreambuf_iterator<char>(receiptInput),
            std::istreambuf_iterator<char>()};
        check(receipt.find(taskId) != std::string::npos,
              "Editor publishes a success receipt for the exact real-provider task");
        check(!fs::exists(approvedPath) && !fs::exists(processingPath),
              "Editor consumes the real AI queue and clears its processing marker");
        return failures == 0 ? 0 : 1;
    }

    Window window;
    const bool windowCreated = window.create("AIGE Editor Integration Test", 960, 540);
    check(windowCreated, "create an SDL3 window with an OpenGL context");
    if (!windowCreated) {
        fs::remove_all(root, error);
        return 1;
    }

    const bool contextCurrent =
        SDL_GL_MakeCurrent(window.native(), window.context()) &&
        SDL_GL_GetCurrentContext() == window.context();
    if (!contextCurrent) {
        std::cerr << "[ERROR] Could not make the SDL OpenGL context current: "
                  << SDL_GetError() << '\n';
    }
    check(contextCurrent, "make the SDL3 OpenGL context current before Editor initialization");
    if (!contextCurrent) {
        window.destroy();
        fs::remove_all(root, error);
        return 1;
    }

    if (!hasOpenGL33EntryPoints()) {
        std::cout << "[SKIP] This machine's OpenGL driver does not expose the "
                     "OpenGL 3.3 entry points required by the ImGui renderer. "
                     "The SDL context exists, but a rendered-frame smoke test "
                     "cannot run in this environment.\n";
        window.destroy();
        fs::remove_all(root, error);
        return 77;
    }

    Scene scene;
    Editor editor;
    const bool editorInitialized = editor.initialize(window);
    check(editorInitialized, "initialize the production Editor and ImGui backends");
    if (!editorInitialized) {
        window.destroy();
        fs::remove_all(root, error);
        return 1;
    }

    check(editor.openProjectFromPath(scene, root.string()),
          "open the project through the production Editor project-opening path");

    const std::string taskId = "task-0123456789abcdef0123456789abcdef";
    const std::string plan =
        "AIGE_APPROVED_PLAN_V1\n" +
        taskId + "\n" +
        "2\n" +
        "CREATE_ENTITY\tGeneratedPlayer\n" +
        "SET_TRANSFORM\tGeneratedPlayer\t2.0\t3.0\t4.0\t\t\t\t1.0\t1.0\t1.0\n";
    const fs::path aiDirectory = root / ".aige" / "ai";
    const fs::path approvedPath = aiDirectory / "approved.plan";
    const fs::path processingPath = aiDirectory / "approved.plan.processing";
    const fs::path receiptPath = aiDirectory / "last_result.txt";
    check(writeFile(approvedPath, plan),
          "write the serialized approved.plan into the opened project's AI queue");

    // Drive the same frame path used by the desktop runtime. The approved plan
    // is consumed from Editor::render(), not by calling its queue handler directly.
    editor.beginFrame();
    editor.render(scene);
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    window.swap();

    EntityId generated = InvalidEntity;
    for (const EntityId id : scene.entities()) {
        const NameComponent* name = scene.name(id);
        if (name && name->value == (externalProject ? "Player" : "GeneratedPlayer")) {
            generated = id;
            break;
        }
    }
    const TransformComponent* transform =
        generated == InvalidEntity ? nullptr : scene.transform(generated);
    check(generated != InvalidEntity && transform != nullptr,
          "production Editor processing creates the approved entity in the live scene");
    check(transform && std::isfinite(transform->value.position.x) &&
          std::isfinite(transform->value.position.y) &&
          std::isfinite(transform->value.position.z) &&
          (externalProject ||
           (transform->value.position.x == 2.0f &&
            transform->value.position.y == 3.0f &&
            transform->value.position.z == 4.0f)),
          "production Editor processing applies the approved transform");

    Scene reopenedScene;
    const bool scenePersisted =
        reopenedScene.loadFromFile((root / "Scenes" / "Main.aige").string());
    bool persistedEntity = false;
    if (scenePersisted) {
        for (const EntityId id : reopenedScene.entities()) {
            const NameComponent* name = reopenedScene.name(id);
            if (name && name->value == (externalProject ? "Player" : "GeneratedPlayer")) {
                const TransformComponent* saved = reopenedScene.transform(id);
                persistedEntity = saved && transform &&
                    std::abs(saved->value.position.x - transform->value.position.x) < 0.0001f &&
                    std::abs(saved->value.position.y - transform->value.position.y) < 0.0001f &&
                    std::abs(saved->value.position.z - transform->value.position.z) < 0.0001f;
                break;
            }
        }
    }
    check(persistedEntity,
          "the Editor-saved scene reopens with the generated entity and transform");

    std::ifstream receiptInput(receiptPath, std::ios::binary);
    const std::string receipt{
        std::istreambuf_iterator<char>(receiptInput),
        std::istreambuf_iterator<char>()};
    check(receipt.find(taskId) != std::string::npos,
          "the Editor publishes a success receipt for the exact approved task");
    check(!fs::exists(approvedPath) && !fs::exists(processingPath),
          "the Editor consumes the approved queue and removes its processing marker");

    editor.shutdown();
    window.destroy();
    if (!externalProject) fs::remove_all(root, error);
    return failures == 0 ? 0 : 1;
}
