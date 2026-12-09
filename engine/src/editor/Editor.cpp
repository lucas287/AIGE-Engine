#include "aige/editor/Editor.hpp"

#include "imgui.h"
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/common.hpp>
#include <string>

#include "imgui_impl_sdl3.h"
#include "imgui_impl_opengl3.h"

namespace aige {

bool Editor::initialize(Window& window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    ImGui::StyleColorsDark();

    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;

    if (!ImGui_ImplSDL3_InitForOpenGL(window.native(), window.context())) {
        ImGui::DestroyContext();
        return false;
    }

    if (!ImGui_ImplOpenGL3_Init("#version 330 core")) {
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    initialized_ = true;
    return true;
}

void Editor::beginFrame() {
    if (!initialized_) return;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void Editor::drawMenuBar() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Arquivo")) {
            ImGui::MenuItem("Novo projeto");
            ImGui::MenuItem("Abrir projeto");
            ImGui::MenuItem("Salvar cena");
            ImGui::Separator();
            ImGui::MenuItem("Sair");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Editar")) {
            ImGui::MenuItem("Desfazer");
            ImGui::MenuItem("Refazer");
            ImGui::Separator();
            ImGui::MenuItem("Preferencias");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Ajuda")) {
            ImGui::MenuItem("Documentacao");
            ImGui::MenuItem("Sobre a AIGE");
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}

void Editor::drawHierarchy(Scene& scene) {
    ImGui::SetNextWindowPos(ImVec2(10, 60), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(240, 420), ImGuiCond_FirstUseEver);
    ImGui::Begin("Hierarchy");

    ImGui::Text("Cena atual");
    ImGui::Separator();

    if (ImGui::Button("+ Criar objeto", ImVec2(-1, 0))) {
        const std::string newName = "Entity " + std::to_string(scene.entities().size() + 1);
        selectedEntity_ = scene.createEntity(newName);
    }

    const bool canDeleteSelection =
        selectedEntity_ != InvalidEntity && scene.exists(selectedEntity_);

    if (!canDeleteSelection) ImGui::BeginDisabled();
    if (ImGui::Button("Excluir selecionado", ImVec2(-1, 0)) && canDeleteSelection) {
        scene.destroyEntity(selectedEntity_);
        selectedEntity_ = InvalidEntity;
    }
    if (!canDeleteSelection) ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::Text("Objetos: %zu", scene.entities().size());

    for (const EntityId id : scene.entities()) {
        const NameComponent* entityName = scene.name(id);
        if (!entityName) continue;

        ImGui::PushID(static_cast<int>(id));
        const bool selected = selectedEntity_ == id;
        if (ImGui::Selectable(entityName->value.c_str(), selected)) {
            selectedEntity_ = id;
        }
        ImGui::PopID();
    }

    if (!scene.exists(selectedEntity_)) {
        selectedEntity_ = InvalidEntity;
    }

    ImGui::End();
}

void Editor::drawInspector(Scene& scene) {
    ImGui::SetNextWindowPos(ImVec2(970, 60), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(300, 420), ImGuiCond_FirstUseEver);
    ImGui::Begin("Inspector");

    if (selectedEntity_ == InvalidEntity || !scene.exists(selectedEntity_)) {
        ImGui::Text("Nenhum objeto selecionado");
        ImGui::Separator();
        ImGui::Text("Selecione um objeto na Hierarchy.");
        ImGui::End();
        return;
    }

    const NameComponent* entityName = scene.name(selectedEntity_);
    TransformComponent* transform = scene.transform(selectedEntity_);

    ImGui::Text("%s", entityName ? entityName->value.c_str() : "Entity");
    ImGui::Separator();

    if (transform) {
        ImGui::Text("Transform");
        ImGui::DragFloat3("Position", glm::value_ptr(transform->value.position), 0.05f);

        glm::vec3 rotationDegrees = glm::degrees(transform->value.rotationEuler);
        if (ImGui::DragFloat3("Rotation", glm::value_ptr(rotationDegrees), 0.5f)) {
            transform->value.rotationEuler = glm::radians(rotationDegrees);
        }

        ImGui::DragFloat3("Scale", glm::value_ptr(transform->value.scale), 0.05f, 0.01f, 100.0f);
    }

    ImGui::End();
}

void Editor::drawConsole() {
    ImGui::SetNextWindowPos(ImVec2(260, 510), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(700, 180), ImGuiCond_FirstUseEver);
    ImGui::Begin("Console");
    ImGui::Text("AIGE Engine iniciada.");
    ImGui::Text("Renderer: OpenGL 3.3 Core");
    ImGui::Text("Interface: Dear ImGui");
    ImGui::End();
}

void Editor::render(Scene& scene) {
    if (!initialized_) return;

    drawMenuBar();
    ImGui::DockSpaceOverViewport(
        0,
        ImGui::GetMainViewport(),
        ImGuiDockNodeFlags_PassthruCentralNode
    );

    drawHierarchy(scene);
    drawInspector(scene);
    drawConsole();

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void Editor::shutdown() {
    if (!initialized_) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
}

}
