#pragma once

// CS 1.6 radar: the round top-left radar. A dark translucent disc, the radar sprite (green rings and
// view cone) on top, and a dot for each living teammate. No overview map picture, like stock 1.6.

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "render/sprite.h"

namespace ui {

struct RadarDot {
    float x, y; // world position
};

class Radar {
public:
    // Half of the radar's width in world units: how much of the map is visible around you.
    static constexpr float kRange = 1100.f;

    void init(SDL_Renderer* r, const std::string& assets) {
        spr::Sprite s;
        if (s.load(assets + "sprites/radar640.spr") && !s.frames.empty()) {
            const spr::Frame& f = s.frames[0];
            frame_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, f.w, f.h);
            if (frame_) {
                SDL_UpdateTexture(frame_, nullptr, f.rgba.data(), f.w * 4);
                SDL_SetTextureBlendMode(frame_, SDL_BLENDMODE_ADD); // black adds nothing
            }
        }
    }

    // pyaw: view yaw in degrees. mates: living teammates (not including you).
    void draw(SDL_Renderer* r, int w, int h, const std::string& map, float px, float py, float pyaw,
              bool ct, const std::vector<RadarDot>& mates, float sx = 1.f) {
        // sx: horizontal stretch (same as the HUD) so the radar widens with "Stretch to fill"
        (void)w;
        (void)map;
        const float scale = std::max(1.f, float(h) / 480.f);
        const float size = std::floor(128.f * scale), margin = std::floor(6.f * scale);
        const float cx = (margin + size * .5f) * sx, cy = margin + size * .5f, rad = size * .5f;
        const float U = 2.f * kRange / size; // world units per radar pixel
        const float yaw = pyaw * 0.01745329252f;
        const float fx = std::cos(yaw), fy = std::sin(yaw);  // forward
        const float rx_ = std::sin(yaw), ry_ = -std::cos(yaw); // right
        SDL_SetRenderScale(r, 1.f, 1.f);

        // dark green translucent backing disc
        constexpr int kSeg = 48;
        std::vector<SDL_Vertex> fan;
        std::vector<int> idx;
        SDL_Vertex c{};
        c.position = {cx, cy};
        c.color = SDL_FColor{0.f, .08f, 0.f, .55f};
        fan.push_back(c);
        for (int i = 0; i < kSeg; ++i) {
            const float a = float(i) / kSeg * 6.2831853f;
            SDL_Vertex v = c;
            v.position = {cx + std::cos(a) * rad * sx, cy + std::sin(a) * rad};
            fan.push_back(v);
            idx.push_back(0);
            idx.push_back(1 + i);
            idx.push_back(1 + (i + 1) % kSeg);
        }
        SDL_RenderGeometry(r, nullptr, fan.data(), int(fan.size()), idx.data(), int(idx.size()));

        if (frame_) { // the green rings / view cone
            const SDL_FRect dst{cx - rad * sx, cy - rad, size * sx, size};
            SDL_SetTextureAlphaMod(frame_, 200);
            SDL_RenderTexture(r, frame_, nullptr, &dst);
        }

        // teammate dots (1.6 draws no marker for yourself; the sprite is your position)
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        const float dot = std::max(3.f, std::floor(3.f * scale));
        // CS 1.6 team colors: CT light blue, T red
        const Uint8 cr = ct ? 100 : 255, cg = ct ? 100 : 40, cb = ct ? 255 : 40;
        for (const RadarDot& m : mates) {
            const float dx = m.x - px, dy = m.y - py;
            float ox = (dx * rx_ + dy * ry_) / U, oy = -(dx * fx + dy * fy) / U; // unstretched radar px
            const float len = std::hypot(ox, oy), lim = rad - dot;
            if (len > lim) { // out of range: stays on the rim
                ox *= lim / len;
                oy *= lim / len;
            }
            const SDL_FRect d{std::floor(cx + (ox - dot * .5f) * sx), std::floor(cy + oy - dot * .5f), std::max(1.f, std::floor(dot * sx)), dot};
            SDL_SetRenderDrawColor(r, cr, cg, cb, 255);
            SDL_RenderFillRect(r, &d);
        }
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    }

private:
    SDL_Texture* frame_ = nullptr;
};

} // namespace ui
