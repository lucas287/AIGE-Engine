
#include "aige/editor/Editor.hpp"

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_opengl3.h"

namespace aige {

bool Editor::initialize(Window& window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    ImGui::StyleColorsDark();

    // Aparência da interface
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;

    if (!ImGui_ImplSDL3_InitForOpenGL(
        window.native(),
        window.context()
    )) {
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

void Editor::drawHierarchy() {
    ImGui::SetNextWindowPos(
        ImVec2(10, 60),
        ImGuiCond_FirstUseEver
    );

    ImGui::SetNextWindowSize(
        ImVec2(240, 420),
        ImGuiCond_FirstUseEver
    );

    ImGui::Begin("Hierarchy");

    ImGui::Text("Cena atual");
    ImGui::Separator();

    ImGui::BulletText("Main Camera");
    ImGui::BulletText("First Entity");

    ImGui::End();
}

void Editor::drawInspector() {
    ImGui::SetNextWindowPos(
        ImVec2(970, 60),
        ImGuiCond_FirstUseEver
    );

    ImGui::SetNextWindowSize(
        ImVec2(300, 420),
        ImGuiCond_FirstUseEver
    );

    ImGui::Begin("Inspector");

    ImGui::Text("Nenhum objeto selecionado");
    ImGui::Separator();

    ImGui::Text("Selecione um objeto na Hierarchy.");

    ImGui::End();
}

void Editor::drawConsole() {
    ImGui::SetNextWindowPos(
        ImVec2(260, 510),
        ImGuiCond_FirstUseEver
    );

    ImGui::SetNextWindowSize(
        ImVec2(700, 180),
        ImGuiCond_FirstUseEver
    );

    ImGui::Begin("Console");

    ImGui::Text("AIGE Engine iniciada.");
    ImGui::Text("Renderer: OpenGL 3.3 Core");
    ImGui::Text("Interface: Dear ImGui");

    ImGui::End();
}

void Editor::render() {
    if (!initialized_) return;

    drawMenuBar();

    // Area central transparente para visualizar o renderizador 3D
    ImGui::DockSpaceOverViewport(
        0,
        ImGui::GetMainViewport(),
        ImGuiDockNodeFlags_PassthruCentralNode
    );

    drawHierarchy();
    drawInspector();
    drawConsole();

    ImGui::Render();

    ImGui_ImplOpenGL3_RenderDrawData(
        ImGui::GetDrawData()
    );
}

void Editor::shutdown() {
    if (!initialized_) return;

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();

    ImGui::DestroyContext();

    initialized_ = false;
}

}
