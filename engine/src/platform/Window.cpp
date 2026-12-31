#include "aige/platform/Window.hpp"
#include "aige/core/Log.hpp"
#include "imgui_impl_sdl3.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#endif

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

#ifdef _WIN32
    // The native Editor is a separate SDL process from the Electron Launcher.
    // Load the same branded ICO beside aige_runtime.exe and apply it to both
    // Windows title-bar and taskbar icon slots.
    char* basePath = SDL_GetBasePath();
    if (basePath) {
        const std::string iconPath = std::string(basePath) + "aige-icon.ico";
        SDL_free(basePath);
        const int wideLength = MultiByteToWideChar(CP_UTF8, 0, iconPath.c_str(), -1, nullptr, 0);
        if (wideLength > 0) {
            std::wstring widePath(static_cast<size_t>(wideLength), L'\\0');
            MultiByteToWideChar(CP_UTF8, 0, iconPath.c_str(), -1, widePath.data(), wideLength);
            HICON icon = static_cast<HICON>(LoadImageW(
                nullptr, widePath.c_str(), IMAGE_ICON, 0, 0,
                LR_LOADFROMFILE | LR_DEFAULTSIZE));
            if (icon) {
                const SDL_PropertiesID properties = SDL_GetWindowProperties(window_);
                HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(
                    properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
                if (hwnd) {
                    SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
                    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
                    iconHandle_ = icon;
                } else {
                    DestroyIcon(icon);
                }
            } else {
                log(LogLevel::Warning, "Could not load the AIGE window icon (aige-icon.ico).");
            }
        }
    }
#endif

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
#ifdef _WIN32
    if (iconHandle_) DestroyIcon(static_cast<HICON>(iconHandle_));
    iconHandle_ = nullptr;
#endif
    context_ = nullptr; window_ = nullptr;
    SDL_Quit();
}
}
