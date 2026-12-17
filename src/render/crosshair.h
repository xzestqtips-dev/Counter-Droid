#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include "game/weapons.h"
#include "render/ui_settings.h"

namespace ui {
inline void drawCrosshair(SDL_Renderer *r,
                          float cx,
                          float cy,
                          float scale,
                          int color,
                          int size,
                          float gapUnits = 4.f,
                          float lenUnits = 5.f) {
    color = std::clamp(color, 0, kNumCrossColors - 1);
    size = std::clamp(size, 0, kNumCrossSizes - 1);
    // Touch screens are dense: keep arms at least 2 px thick and 3 px long (sizes stay distinct) so
    // they never collapse into dots, whatever the size setting or resolution.
    const float len = std::max(
        3.f, std::floor(lenUnits * float(kCrossLen[size]) / float(kCrossLen[2]) * scale + .5f));
    const float gap = std::max(3.f, std::floor(gapUnits * scale + .5f)),
                th = std::max(2.f, std::floor(scale * .75f + .5f));
    cx = std::floor(cx);
    cy = std::floor(cy);
    const float x = cx - std::floor(th * .5f), y = cy - std::floor(th * .5f);
    auto arms = [&](float grow) {
        return std::array<SDL_FRect, 4>{
            {{x - grow, y - gap - len - grow, th + 2 * grow, len + 2 * grow},
             {x - grow, y + th + gap - grow, th + 2 * grow, len + 2 * grow},
             {x - gap - len - grow, y - grow, len + 2 * grow, th + 2 * grow},
             {x + th + gap - grow, y - grow, len + 2 * grow, th + 2 * grow}}};
    };
    const CrossColor &c = kCrossColors[color];
    SDL_SetRenderScale(r, 1.f, 1.f);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    // dark outline so it stays visible on bright walls (dust, sky)
    SDL_SetRenderDrawColor(r, 0, 0, 0, 140);
    for (const SDL_FRect &a : arms(1.f)) {
        SDL_RenderFillRect(r, &a);
    }
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    for (const SDL_FRect &a : arms(0.f)) {
        SDL_RenderFillRect(r, &a);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

struct CrosshairDyn {
    float cur = 0.f, base = 4.f;
    int lastShots = 0;
    cs::Id lastId = cs::Id::None;

    static void weaponGap(cs::Id id, float &dist, float &delta) {
        using I = cs::Id;
        dist = 4.f;
        delta = 3.f;
        switch (id) {
        case I::P228:
        case I::HEGrenade:
        case I::Smoke:
        case I::FiveSeven:
        case I::USP:
        case I::Glock18:
        case I::AWP:
        case I::Flashbang:
        case I::Deagle:
            dist = 8.f;
            break;
        case I::XM1014:
            dist = 9.f;
            delta = 4.f;
            break;
        case I::UMP45:
        case I::M249:
            dist = 6.f;
            break;
        case I::Scout:
        case I::SG550:
        case I::SG552:
            dist = 5.f;
            break;
        case I::MAC10:
            dist = 9.f;
            break;
        case I::AUG:
            dist = 3.f;
            break;
        case I::MP5N:
            dist = 6.f;
            delta = 2.f;
            break;
        case I::M3:
            dist = 8.f;
            delta = 6.f;
            break;
        case I::TMP:
        case I::Knife:
        case I::P90:
            dist = 7.f;
            break;
        case I::G3SG1:
            dist = 6.f;
            delta = 4.f;
            break;
        case I::AK47:
            delta = 4.f;
            break;
        default:
            break;
        }
    }

    void update(cs::Id id, int shots, bool onGround, bool ducking, float speed2D, float dt) {
        float dist, delta;
        weaponGap(id, dist, delta);
        if (!onGround) {
            dist *= 2.f;
        } else if (ducking) {
            dist *= 0.5f;
        } else if (speed2D > 140.f) {
            dist *= 1.5f;
        }
        if (id != lastId) {
            cur = dist;
            lastShots = shots;
        } else if (shots > lastShots) {
            cur = std::min(15.f, cur + delta);
        } else {
            cur -= (0.013f * cur + 0.1f) * dt * 100.f;
        }
        cur = std::max(cur, dist);
        base = dist;
        lastShots = shots;
        lastId = id;
    }

    float length() const {
        return (cur - base) * 0.5f + 5.f;
    }
};
} // namespace ui
