#include <SDL3/SDL.h>
#include "render/player_view.h"
#include <cstdlib>
#include <string>

int main(int argc, char **argv) {
    std::string assets = argc > 1 ? argv[1] : "assets/cstrike/";
    const char *out = argc > 2 ? argv[2] : "bot.bmp";
    const int model = argc > 3 ? atoi(argv[3]) : 4;
    const std::string weapon = argc > 4 ? argv[4] : "ak47";
    const float yaw = argc > 5 ? float(atof(argv[5])) : 90.f;
    const int act = argc > 6 ? atoi(argv[6]) : 0;
    pv::PlayerView v;
    if (!v.load(assets + "models/player/", mdl::defaultFileReader())) {
        SDL_Log("no player models");
        return 1;
    }
    if (!v.setWeapon(weapon)) {
        SDL_Log("weapon %s not found", weapon.c_str());
    }
    const int W = 360, H = 480;
    wr::Framebuffer fb;
    fb.resize(W, H);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const uint8_t c = y < H * 3 / 4 ? uint8_t(70 + 30 * y / H)
                                            : uint8_t(110 - 20 * (y - H * 3 / 4) / (H / 4));
            fb.px[size_t(y) * W + x] =
                0xFF000000u | (uint32_t(c + 10) << 16) | (uint32_t(c + 4) << 8) | c;
        }
    }
    pv::Actor a;
    a.model = model;
    a.pos[0] = 150.f;
    a.pos[1] = a.pos[2] = 0.f;
    a.yaw = yaw;
    a.weapon = "";
    v.drive(a, true, false, 0.f);
    if (act) {
        v.play(a, pv::Action(act));
    }
    v.setAction(pv::Action(act));
    a.time = 0.3f;
    const wr::Camera cam{{0.f, 0.f, 0.f}, 0.f, 0.f, 0.f, 36.f};
    const int n = v.render(nullptr, {a}, cam, fb);
    SDL_Log("actors drawn: %d, weapon bones matched: %d", n, v.matchedBones());
    SDL_Surface *s = SDL_CreateSurfaceFrom(W, H, SDL_PIXELFORMAT_RGBA32, fb.px.data(), W * 4);
    SDL_Surface *big = SDL_CreateSurface(W * 2, H * 2, SDL_PIXELFORMAT_RGBA32);
    SDL_BlitSurfaceScaled(s, nullptr, big, nullptr, SDL_SCALEMODE_NEAREST);
    SDL_SaveBMP(big, out);
    return 0;
}
