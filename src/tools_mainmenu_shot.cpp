#include <SDL3/SDL.h>
#include "game/game.h"
#include "render/main_menu.h"
#include "render/retro_ui.h"
#include "render/world_raster.h"
#include <cmath>
#include <cstdlib>

int main(int argc, char **argv) {
    std::string assets = argc > 1 ? argv[1] : "assets/cstrike/";
    const char *out = argc > 2 ? argv[2] : "shot.bmp";
    int w = argc > 3 ? atoi(argv[3]) : 1280, h = argc > 4 ? atoi(argv[4]) : 720,
        page = argc > 5 ? atoi(argv[5]) : 0;
    bool inGame = argc > 6 && atoi(argv[6]);
    int sel = argc > 7 ? atoi(argv[7]) : 0;
    SDL_Surface *s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(s);
    {
        size_t n = 0;
        void *d = SDL_LoadFile((assets + "menu.cfg").c_str(), &n);
        if (d) {
            retro::loadTheme(std::string(static_cast<const char *>(d), n));
            SDL_free(d);
        }
    }
    Game g;
    g.init(assets, "de_dust2", false);
    if (g.map()) {
        const int ih = 360, iw = w * ih / h;
        wr::Framebuffer fb;
        fb.resize(iw, ih);
        const PlayerState &p = g.player();
        wr::Camera cam{
            {p.origin[0], p.origin[1], p.origin[2] + g.viewHeight()}, 0.f, 25.f, 0.f, 90.f};
        const float k = 0.01745329252f;
        cam.fov =
            2.f * std::atan(std::tan(cam.fov * 0.5f * k) * (float(iw) / ih) / (4.f / 3.f)) / k;
        wr::render(*g.map(), cam, fb);
        SDL_Surface *src =
            SDL_CreateSurfaceFrom(iw, ih, SDL_PIXELFORMAT_RGBA32, fb.px.data(), iw * 4);
        SDL_BlitSurfaceScaled(src, nullptr, s, nullptr, SDL_SCALEMODE_NEAREST);
        SDL_DestroySurface(src);
    } else {
        SDL_SetRenderDrawColor(r, 90, 80, 60, 255);
        SDL_RenderClear(r);
    }
    MainMenu m;
    m.setInGame(inGame);
    m.show();
    m.loadBackground(r, assets);
    m.loadResources(assets);
    retro::loadScheme(assets + "resource/TrackerScheme.res");
    int n = inGame ? 6 : 4;
    if (page == 1) {
        for (int i = 0; i < (inGame ? 4 : 2); ++i) {
            m.onKey(SDL_SCANCODE_DOWN);
        }
        m.onKey(SDL_SCANCODE_RETURN);
    }
    if (page == 2) {
        if (inGame) {
            m.onKey(SDL_SCANCODE_DOWN);
        }
        m.onKey(SDL_SCANCODE_RETURN);
    }
    if (page == 3 || page == 6) {
        if (inGame) {
            m.onKey(SDL_SCANCODE_DOWN);
        }
        m.onKey(SDL_SCANCODE_RETURN);
        m.onKey(SDL_SCANCODE_RETURN);
    }
    if (page == 6) {
        m.onKey(SDL_SCANCODE_DOWN);
        m.onKey(SDL_SCANCODE_RETURN);
        m.onText("1");
    }
    if (page == 4) {
        if (inGame) {
            m.onKey(SDL_SCANCODE_DOWN);
        }
        m.onKey(SDL_SCANCODE_RETURN);
        m.onKey(SDL_SCANCODE_DOWN);
        m.onKey(SDL_SCANCODE_RETURN);
    }
    if (page == 7) {
        if (inGame) {
            m.onKey(SDL_SCANCODE_DOWN);
        }
        m.onKey(SDL_SCANCODE_RETURN);
        m.onKey(SDL_SCANCODE_DOWN);
        m.onKey(SDL_SCANCODE_RETURN);
        m.onKey(SDL_SCANCODE_DOWN);
        m.onKey(SDL_SCANCODE_RETURN);
    }
    if (page == 5) {
        if (!inGame) {
            m.onKey(SDL_SCANCODE_DOWN);
        } else {
            m.onKey(SDL_SCANCODE_DOWN), m.onKey(SDL_SCANCODE_DOWN);
        }
        m.onKey(SDL_SCANCODE_RETURN);
    }
    if (page == 0) {
        for (int i = 0; i < sel && i < n; ++i) {
            m.onKey(SDL_SCANCODE_DOWN);
        }
    }
    for (int i = 0; page == 1 && i < sel; ++i) {
        m.onKey(SDL_SCANCODE_RIGHT);
    }
    MenuSettings st;
    st.mode = sel;
    m.draw(r, w, h, 0.016f, st);
    SDL_RenderPresent(r);
    SDL_SaveBMP(s, out);
    return 0;
}
