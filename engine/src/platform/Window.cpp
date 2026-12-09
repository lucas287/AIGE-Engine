#include "aige/platform/Window.hpp"
#include "aige/core/Log.hpp"
#include "imgui_impl_sdl3.h"

namespace aige {
bool Window::create(const std::string& title, int width, int height) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        log(LogLevel::Error, SDL_GetError());
        return false;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    window_ = SDL_CreateWindow(title.c_str(), width, height,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window_) {
        log(LogLevel::Error, SDL_GetError());
        SDL_Quit();
        return false;
    }
    context_ = SDL_GL_CreateContext(window_);
    if (!context_) {
        log(LogLevel::Error, SDL_GetError());
        destroy();
        return false;
    }
    SDL_GL_MakeCurrent(window_, context_);
    return true;
}
void Window::pollEvents(bool& running, const std::function<bool(const SDL_Event&)>& eventHandler) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        const bool handled = eventHandler ? eventHandler(event) : false;
        if (!handled && event.type == SDL_EVENT_QUIT) running = false;
        if (!handled && event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) running = false;
    }
}
void Window::swap() { if (window_) SDL_GL_SwapWindow(window_); }
void* Window::glProcAddress(const char* name) const { return SDL_GL_GetProcAddress(name); }
void Window::destroy() {
    if (context_) SDL_GL_DestroyContext(context_);
    if (window_) SDL_DestroyWindow(window_);
    context_ = nullptr; window_ = nullptr;
    SDL_Quit();
}
}
