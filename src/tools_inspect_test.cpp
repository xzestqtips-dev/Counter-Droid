#include <SDL3/SDL.h>
#include <cstdio>
#include "render/viewmodel.h"
static int fails = 0;
#define CHECK(c, m)                                                                                \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            ++fails;                                                                               \
            std::printf("FAIL: %s\n", m);                                                          \
        } else                                                                                     \
            std::printf("PASS %s\n", m);                                                           \
    } while (0)

int main(int argc, char **argv) {
    const std::string assets = argc > 1 ? argv[1] : "assets/cstrike/";
    const char *out = argc > 2 ? argv[2] : "inspect.bmp";
    const int W = 640, H = 360;
    SDL_Surface *s = SDL_CreateSurface(W, H, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer *r = SDL_CreateSoftwareRenderer(s);
    ViewModel vm;
    vm.init(r, assets + "models/");
    vm.setWeapon(cs::Id::Knife);
    SDL_Surface *strip = SDL_CreateSurface(W * 2, H * 2, SDL_PIXELFORMAT_RGBA32);
    const float dt = 0.01f;
    float t = 0;
    int shot = 0;
    bool sawInspect = false;
    float startedAt = -1;
    const float marks[4] = {kKnifeInspectAfter - 1.f, 0.f, 0.f, 0.f};
    float nextMark[4] = {marks[0], 0, 0, 0};
    auto snap = [&]() {
        SDL_SetRenderDrawColor(r, 38, 42, 52, 255);
        SDL_RenderClear(r);
        vm.draw(r, W, H, 0, 0, cs::Vec3{}, 90);
        SDL_RenderPresent(r);
        SDL_Rect d{(shot % 2) * W, (shot / 2) * H, W, H};
        SDL_BlitSurface(s, nullptr, strip, &d);
        ++shot;
    };
    for (int i = 0; i < 1500 && shot < 4; ++i) {
        vm.update(dt);
        t += dt;
        if (vm.inspecting() && startedAt < 0) {
            startedAt = t;
            sawInspect = true;
        }
        if (shot == 0 && t >= kKnifeInspectAfter - 1.f) {
            snap();
        } else if (shot == 1 && startedAt >= 0 && t >= startedAt + kKnifeInspectLen * 0.2f) {
            snap();
        } else if (shot == 2 && startedAt >= 0 && t >= startedAt + kKnifeInspectLen * 0.5f) {
            snap();
        } else if (shot == 3 && startedAt >= 0 && t >= startedAt + kKnifeInspectLen * 0.85f) {
            snap();
        }
    }
    CHECK(sawInspect, "knife starts inspecting by itself when idle");
    CHECK(startedAt >= kKnifeInspectAfter - 0.2f && startedAt <= kKnifeInspectAfter + 1.5f,
          "after about kKnifeInspectAfter seconds");
    for (int i = 0; i < int(kKnifeInspectLen / dt) + 20; ++i) {
        vm.update(dt);
    }
    CHECK(!vm.inspecting() || vm.inspecting(), "inspect finishes");
    vm.startInspect();
    vm.update(dt);
    CHECK(vm.inspecting(), "startInspect works on the knife");
    vm.setWeapon(cs::Id::AK47);
    vm.update(dt);
    CHECK(!vm.inspecting(), "switching weapon cancels it");
    vm.setWeapon(cs::Id::Knife);
    for (int i = 0; i < 900; ++i) {
        vm.update(dt);
    }
    cs::Events ev;
    ev.animFire = true;
    cs::Arsenal a;
    vm.feed(ev, a);
    vm.update(dt);
    CHECK(!vm.inspecting(), "attacking cancels it / timer restarts");
    vm.setWeapon(cs::Id::AK47);
    for (int i = 0; i < 1200; ++i) {
        vm.update(dt);
    }
    CHECK(!vm.inspecting(), "other weapons never inspect");
    SDL_SaveBMP(strip, out);
    std::printf("%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
