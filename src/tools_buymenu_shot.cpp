// Renders the buy menu offscreen (software renderer) to a BMP: ./buymenu_shot assets/ out.bmp [level tab sel money]
#include <SDL3/SDL.h>
#include "game/game.h"
#include "render/buy_menu.h"
#include <cstdlib>
int main(int argc, char** argv) {
    std::string assets = argc > 1 ? argv[1] : "assets/cstrike/"; const char* out = argc > 2 ? argv[2] : "shot.bmp";
    int w = argc > 3 ? atoi(argv[3]) : 1280, h = argc > 4 ? atoi(argv[4]) : 720;
    int cat = argc > 5 ? atoi(argv[5]) : -1, money = argc > 6 ? atoi(argv[6]) : 800;
    SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* r = SDL_CreateSoftwareRenderer(s);
    Game g; g.init(assets, "", false); g.economy().setMoney(money);
    BuyMenu m; m.init(r, assets);
    SDL_SetRenderDrawColor(r, 120, 100, 70, 255); SDL_RenderClear(r);       // fake world
    SDL_SetRenderDrawColor(r, 60, 80, 110, 255); SDL_FRect sky{0, 0, float(w), h * .4f}; SDL_RenderFillRect(r, &sky);
    m.open();
    if (cat >= 0) { m.onKey(SDL_Scancode(SDL_SCANCODE_1 + cat), g); m.onKey(SDL_SCANCODE_DOWN, g); m.onKey(SDL_SCANCODE_DOWN, g); }
    m.draw(r, w, h, g, 0.016f);
    SDL_RenderPresent(r);
    SDL_SaveBMP(s, out);
    return 0;
}
