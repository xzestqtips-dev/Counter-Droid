// SDL3 main-callbacks entry point (works on desktop and Android).
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "engine/engine.h"

SDL_AppResult SDL_AppInit(void** appstate, int, char**) {
    auto* e = new Engine();
    *appstate = e;
    return e->init(1280, 720, "CS16 SDL3") ? SDL_APP_CONTINUE : SDL_APP_FAILURE;
}
SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* ev) {
    auto* e = static_cast<Engine*>(appstate);
    e->event(*ev);
    return e->wantsQuit ? SDL_APP_SUCCESS : SDL_APP_CONTINUE;
}
SDL_AppResult SDL_AppIterate(void* appstate) {
    static_cast<Engine*>(appstate)->frame();
    return SDL_APP_CONTINUE;
}
void SDL_AppQuit(void* appstate, SDL_AppResult) {
    auto* e = static_cast<Engine*>(appstate);
    if (e) { e->shutdown(); delete e; }
}
