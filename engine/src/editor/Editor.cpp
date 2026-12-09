#include "aige/editor/Editor.hpp"

#include "imgui.h"
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/common.hpp>
#include <string>
#include <cstdio>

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

void Editor::pushUndo(Scene& scene) {
    undoHistory_.push_back(scene.createSnapshot());
    if (undoHistory_.size() > 100) undoHistory_.erase(undoHistory_.begin());
    redoHistory_.clear();
}

void Editor::undo(Scene& scene) {
    if (undoHistory_.empty()) {
        statusMessage_ = "Nada para desfazer.";
        return;
    }
    redoHistory_.push_back(scene.createSnapshot());
    const SceneSnapshot previous = undoHistory_.back();
    undoHistory_.pop_back();
    if (scene.restoreSnapshot(previous)) {
        if (!scene.exists(selectedEntity_)) selectedEntity_ = InvalidEntity;
        statusMessage_ = "Acao desfeita (Ctrl+Z).";
    } else {
        statusMessage_ = "Falha ao desfazer a acao.";
    }
}

void Editor::redo(Scene& scene) {
    if (redoHistory_.empty()) {
        statusMessage_ = "Nada para refazer.";
        return;
    }
    undoHistory_.push_back(scene.createSnapshot());
    const SceneSnapshot next = redoHistory_.back();
    redoHistory_.pop_back();
    if (scene.restoreSnapshot(next)) {
        if (!scene.exists(selectedEntity_)) selectedEntity_ = InvalidEntity;
        statusMessage_ = "Acao refeita (Ctrl+Y).";
    } else {
        statusMessage_ = "Falha ao refazer a acao.";
    }
}

void Editor::drawMenuBar(Scene& scene) {
    // Keyboard shortcuts use the same scene path as the File menu.
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Z, false)) undo(scene);
    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Y, false)) redo(scene);

    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
        statusMessage_ = scene.saveToFile("scenes/untitled.aige")
            ? "Cena salva em scenes/untitled.aige (Ctrl+S)"
            : "Erro ao salvar a cena.";
    }
    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_O, false)) {
        if (scene.loadFromFile("scenes/untitled.aige")) {
            selectedEntity_ = InvalidEntity;
            statusMessage_ = "Cena carregada com sucesso (Ctrl+O).";
        } else {
            statusMessage_ = "Nao foi possivel abrir scenes/untitled.aige";
        }
    }

    if (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_D, false) &&
        selectedEntity_ != InvalidEntity && scene.exists(selectedEntity_)) {
        const NameComponent* sourceName = scene.name(selectedEntity_);
        const TransformComponent* sourceTransform = scene.transform(selectedEntity_);
        if (sourceName && sourceTransform) {
            const std::string duplicateName = sourceName->value + " Copy";
            pushUndo(scene);
            const EntityId duplicate = scene.createEntity(duplicateName);
            if (TransformComponent* duplicateTransform = scene.transform(duplicate)) {
                duplicateTransform->value = sourceTransform->value;
                selectedEntity_ = duplicate;
                statusMessage_ = "Objeto duplicado: " + duplicateName;
            }
        }
    }

    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("Arquivo")) {
            if (ImGui::MenuItem("Salvar cena", "Ctrl+S")) {
                if (scene.saveToFile("scenes/untitled.aige")) {
                    statusMessage_ = "Cena salva em scenes/untitled.aige";
                } else {
                    statusMessage_ = "Erro ao salvar a cena.";
                }
            }

            if (ImGui::MenuItem("Abrir cena", "Ctrl+O")) {
                if (scene.loadFromFile("scenes/untitled.aige")) {
                    selectedEntity_ = InvalidEntity;
                    statusMessage_ = "Cena carregada com sucesso.";
                } else {
                    statusMessage_ = "Nao foi possivel abrir scenes/untitled.aige";
                }
            }

            ImGui::Separator();
            ImGui::MenuItem("Novo projeto", nullptr, false, false);
            ImGui::MenuItem("Sair", nullptr, false, false);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Editar")) {
            if (ImGui::MenuItem("Desfazer", "Ctrl+Z", false, !undoHistory_.empty())) undo(scene);
            if (ImGui::MenuItem("Refazer", "Ctrl+Y", false, !redoHistory_.empty())) redo(scene);
            ImGui::Separator();
            ImGui::MenuItem("Preferencias", nullptr, false, false);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Ajuda")) {
            ImGui::MenuItem("Documentacao", nullptr, false, false);
            ImGui::MenuItem("Sobre a AIGE", nullptr, false, false);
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
        pushUndo(scene);
        selectedEntity_ = scene.createEntity(newName);
        statusMessage_ = "Objeto criado: " + newName;
    }

    const bool canDeleteSelection =
        selectedEntity_ != InvalidEntity && scene.exists(selectedEntity_);

    if (!canDeleteSelection) ImGui::BeginDisabled();
    if (ImGui::Button("Duplicar selecionado  (Ctrl+D)", ImVec2(-1, 0)) && canDeleteSelection) {
        const NameComponent* sourceName = scene.name(selectedEntity_);
        const TransformComponent* sourceTransform = scene.transform(selectedEntity_);
        if (sourceName && sourceTransform) {
            const std::string duplicateName = sourceName->value + " Copy";
            const EntityId duplicate = scene.createEntity(duplicateName);
            if (TransformComponent* duplicateTransform = scene.transform(duplicate)) {
                duplicateTransform->value = sourceTransform->value;
                selectedEntity_ = duplicate;
                statusMessage_ = "Objeto duplicado: " + duplicateName;
            }
        }
    }
    if (ImGui::Button("Excluir selecionado", ImVec2(-1, 0)) && canDeleteSelection) {
        pushUndo(scene);
        scene.destroyEntity(selectedEntity_);
        selectedEntity_ = InvalidEntity;
        statusMessage_ = "Objeto excluido.";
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

    ImGui::Text("Objeto selecionado");
    char nameBuffer[128]{};
    if (entityName) {
        std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", entityName->value.c_str());
    }
    ImGui::SetNextItemWidth(-1.0f);
    const bool nameChanged = ImGui::InputText("Nome", nameBuffer, sizeof(nameBuffer));
    if (ImGui::IsItemActivated()) pushUndo(scene);
    if (nameChanged) {
        if (scene.renameEntity(selectedEntity_, nameBuffer)) {
            statusMessage_ = std::string("Objeto renomeado para: ") + nameBuffer;
        }
    }
    ImGui::Separator();

    ImGui::Text("Ferramenta de transformacao");
    if (ImGui::Button("Mover (Ctrl+1)")) transformMode_ = 0;
    ImGui::SameLine();
    if (ImGui::Button("Rotacionar (Ctrl+2)")) transformMode_ = 1;
    ImGui::SameLine();
    if (ImGui::Button("Escala (Ctrl+3)")) transformMode_ = 2;

    const char* modeName = transformMode_ == 0 ? "Mover" :
                           transformMode_ == 1 ? "Rotacionar" : "Escala";
    ImGui::Text("Modo ativo: %s", modeName);
    ImGui::TextDisabled("Setas: X/Z | PageUp/PageDown: Y");

    if (transform) {
        ImGui::Separator();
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
    ImGui::Text("%s", statusMessage_.c_str());
    ImGui::Text("Renderer: OpenGL 3.3 Core");
    ImGui::Text("Interface: Dear ImGui");
    ImGui::Text("Arquivo da cena: scenes/untitled.aige");
    ImGui::End();
}

void Editor::render(Scene& scene) {
    if (!initialized_) return;

    drawMenuBar(scene);

    ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl && !io.WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_1, false)) transformMode_ = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_2, false)) transformMode_ = 1;
        if (ImGui::IsKeyPressed(ImGuiKey_3, false)) transformMode_ = 2;
    }

    if (!io.WantCaptureKeyboard && selectedEntity_ != InvalidEntity) {
        TransformComponent* selectedTransform = scene.transform(selectedEntity_);
        if (selectedTransform) {
            const bool transformKeyPressed =
                ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) ||
                ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) ||
                ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) ||
                ImGui::IsKeyPressed(ImGuiKey_DownArrow, false) ||
                ImGui::IsKeyPressed(ImGuiKey_PageUp, false) ||
                ImGui::IsKeyPressed(ImGuiKey_PageDown, false);
            if (transformKeyPressed) pushUndo(scene);
            constexpr float moveStep = 0.1f;
            constexpr float rotateStep = 0.08726646f;
            constexpr float scaleStep = 0.1f;
            const float step = transformMode_ == 0 ? moveStep :
                               transformMode_ == 1 ? rotateStep : scaleStep;
            glm::vec3* target = transformMode_ == 0 ? &selectedTransform->value.position :
                                transformMode_ == 1 ? &selectedTransform->value.rotationEuler :
                                                     &selectedTransform->value.scale;
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) (*target).x -= step;
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) (*target).x += step;
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false)) (*target).z -= step;
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) (*target).z += step;
            if (ImGui::IsKeyPressed(ImGuiKey_PageUp, false)) (*target).y += step;
            if (ImGui::IsKeyPressed(ImGuiKey_PageDown, false)) (*target).y -= step;
            if (transformMode_ == 2) {
                selectedTransform->value.scale = glm::max(
                    selectedTransform->value.scale, glm::vec3(0.01f)
                );
            }
        }
    }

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
