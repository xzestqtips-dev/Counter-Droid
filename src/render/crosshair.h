#pragma once
// The in-game crosshair (CS 1.6 style: four arms around a gap, one colour, a dark outline so it reads on any wall). Used by the HUD and the
// Options > Crosshair preview. `scale` = pixels per 720p pixel (h / 720 in game).
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include "render/ui_settings.h"

namespace ui {
inline void drawCrosshair(SDL_Renderer* r, float cx, float cy, float scale, int color, int size, float extraGap = 0.f) {
    color = std::clamp(color, 0, kNumCrossColors - 1); size = std::clamp(size, 0, kNumCrossSizes - 1);
    const float len = std::max(2.f, std::floor(float(kCrossLen[size]) * scale + .5f));
    const float gap = std::max(2.f, std::floor((3.f + extraGap) * scale + .5f)), th = std::max(1.f, std::floor(scale + .5f));
    cx = std::floor(cx); cy = std::floor(cy);
    const float hx = std::floor(th * .5f);
    const SDL_FRect arms[4] = {{cx - hx, cy - gap - len, th, len}, {cx - hx, cy + gap, th, len}, {cx - gap - len, cy - hx, len, th}, {cx + gap, cy - hx, len, th}};
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    for (const SDL_FRect& a : arms) { const SDL_FRect o{a.x - 1, a.y - 1, a.w + 2, a.h + 2}; SDL_RenderFillRect(r, &o); }
    const CrossColor& c = kCrossColors[color];
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    for (const SDL_FRect& a : arms) SDL_RenderFillRect(r, &a);
}

// Eases the crosshair gap open/closed from the weapon's spread (cs::Arsenal::currentSpread()). `extra` is in 720p pixels.
struct CrosshairDyn {
    static constexpr float kPxPerSpread = 480.f;   // (720/2) / tan(45deg * 0.75): 4:3 base FOV 90
    static constexpr float kMaxExtra = 40.f;
    float extra = 0.f;
    void update(float spread, float dt, bool hidden) {
        const float target = hidden ? 0.f : std::min(kMaxExtra, spread * kPxPerSpread);
        const float k = target > extra ? 22.f : 7.f;   // opens fast, closes slower
        extra += (target - extra) * std::min(1.f, k * dt);
    }
    void flare(float px = 4.f) { extra = std::min(kMaxExtra, extra + px); }   // call once per shot
};
}  // namespace ui
