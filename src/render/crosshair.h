#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "game/weapons.h"
#include "platform/gamefs.h"
#include "render/sprite.h"
#include "render/ui_settings.h"

namespace ui {
// cl_crosshair_translucent alpha, and cl_crosshair_size "auto": pick the size from the screen width.
constexpr int kCrossTranslucentAlpha = 150;
inline int autoCrossSize(int screenW) { return screenW < 640 ? 1 : screenW < 1024 ? 2 : 3; }

inline void drawCrosshair(SDL_Renderer* r, float cx, float cy, float scale, int color, int size,
                          float gapUnits = 4.f, float lenUnits = 5.f, int alpha = 255) {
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
    const CrossColor& c = kCrossColors[color];
    SDL_SetRenderScale(r, 1.f, 1.f);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    // dark outline so it stays visible on bright walls (dust, sky)
    SDL_SetRenderDrawColor(r, 0, 0, 0, Uint8(140 * alpha / 255));
    for (const SDL_FRect& a : arms(1.f)) {
        SDL_RenderFillRect(r, &a);
    }
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, Uint8(std::clamp(alpha, 0, 255)));
    for (const SDL_FRect& a : arms(0.f)) {
        SDL_RenderFillRect(r, &a);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

// The original CS 1.6 crosshair: a cell of sprites/crosshairs.spr, tinted with the chosen colour.
// Each weapon's sprites/weapon_<name>.txt names its cell ("crosshair 640 crosshairs 24 0 24 24")
// and the cell shown over an enemy ("autoaim 640 crosshairs 0 72 24 24"); the defaults below are
// what every stock CS 1.6 weapon uses.
struct CrosshairSprite {
    struct Cell {
        float x = 24.f, y = 0.f, w = 24.f, h = 24.f;         // crosshair
        float ax = 0.f, ay = 72.f, aw = 24.f, ah = 24.f;     // autoaim (enemy under the crosshair)
    };
    SDL_Texture* tex = nullptr;
    std::string assets;
    std::map<int, Cell> cells;

    bool load(SDL_Renderer* r, const std::string& assetDir) {
        assets = assetDir;
        spr::Sprite s;
        std::string err;
        if (!s.load(assets + "sprites/crosshairs.spr", &err) || s.frames.empty()) {
            return false;
        }
        const spr::Frame& f = s.frames[0];
        std::vector<uint8_t> px = f.rgba;
        for (size_t i = 0; i + 3 < px.size(); i += 4) { // keep only the shape, so colour-mod tints it
            px[i] = px[i + 1] = px[i + 2] = 255;
        }
        tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, f.w, f.h);
        if (!tex) {
            return false;
        }
        SDL_UpdateTexture(tex, nullptr, px.data(), f.w * 4);
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        return true;
    }

    // Reads the crosshair/autoaim lines of sprites/weapon_<name>.txt (once per weapon).
    const Cell& cell(cs::Id id) {
        auto it = cells.find(int(id));
        if (it != cells.end()) {
            return it->second;
        }
        Cell c;
        std::string n = cs::name(id);
        if (n == "mp5") {
            n = "mp5navy";
        } else if (n == "smoke") {
            n = "smokegrenade";
        }
        size_t len = 0;
        if (void* d = gfs::load((assets + "sprites/weapon_" + n + ".txt").c_str(), &len)) {
            std::istringstream in(std::string(static_cast<const char*>(d), len));
            SDL_free(d);
            std::string row;
            while (std::getline(in, row)) {
                std::istringstream ls(row);
                std::string key, sheet;
                int res = 0;
                float x, y, w, h;
                if (!(ls >> key >> res >> sheet >> x >> y >> w >> h) || res != 640 ||
                    sheet != "crosshairs") {
                    continue;
                }
                if (key == "crosshair") {
                    c.x = x, c.y = y, c.w = w, c.h = h;
                } else if (key == "autoaim") {
                    c.ax = x, c.ay = y, c.aw = w, c.ah = h;
                }
            }
        }
        return cells.emplace(int(id), c).first->second;
    }

    bool draw(SDL_Renderer* r, float cx, float cy, float scale, int color, int size, cs::Id weapon,
              bool onEnemy = false, int alpha = 255) {
        if (!tex) {
            return false;
        }
        color = std::clamp(color, 0, kNumCrossColors - 1);
        size = std::clamp(size, 0, kNumCrossSizes - 1);
        const Cell& c = cell(weapon);
        const SDL_FRect src = onEnemy ? SDL_FRect{c.ax, c.ay, c.aw, c.ah}
                                      : SDL_FRect{c.x, c.y, c.w, c.h};
        const CrossColor& col = kCrossColors[color];
        const float d = std::max(6.f, std::floor(src.w * scale * float(kCrossLen[size]) /
                                                     float(kCrossLen[2]) +
                                                 .5f));
        const SDL_FRect dst{std::floor(cx - d * .5f), std::floor(cy - d * .5f), d, d};
        SDL_SetRenderScale(r, 1.f, 1.f);
        SDL_SetTextureColorMod(tex, col.r, col.g, col.b);
        SDL_SetTextureAlphaMod(tex, Uint8(std::clamp(alpha, 0, 255)));
        SDL_RenderTexture(r, tex, &src, &dst);
        return true;
    }
};

struct CrosshairDyn {
    float cur = 0.f, base = 4.f;
    int lastShots = 0;
    cs::Id lastId = cs::Id::None;

    static void weaponGap(cs::Id id, float& dist, float& delta) {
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
        case I::Deagle: dist = 8.f; break;
        case I::XM1014:
            dist = 9.f;
            delta = 4.f;
            break;
        case I::UMP45:
        case I::M249: dist = 6.f; break;
        case I::Scout:
        case I::SG550:
        case I::SG552: dist = 5.f; break;
        case I::MAC10: dist = 9.f; break;
        case I::AUG: dist = 3.f; break;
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
        case I::P90: dist = 7.f; break;
        case I::G3SG1:
            dist = 6.f;
            delta = 4.f;
            break;
        case I::AK47: delta = 4.f; break;
        default: break;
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

    float length() const { return (cur - base) * 0.5f + 5.f; }
};
} // namespace ui
