#pragma once

#include <SDL3/SDL.h>
#include <string>
#include <functional>

namespace aige {

class Window {
public:
    bool create(const std::string& title, int width, int height);
    void pollEvents(bool& running, const std::function<bool(const SDL_Event&)>& eventHandler = {});
    void swap();

    void* glProcAddress(const char* name) const;

    SDL_Window* native() const {
        return window_;
    }

    SDL_GLContext context() const {
        return context_;
    }

    void destroy();

private:
    SDL_Window* window_{nullptr};
    SDL_GLContext context_{nullptr};
    void* iconHandle_{nullptr};
};

}
