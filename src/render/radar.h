#pragma once

// CS 1.6 radar: the round top-left minimap. The map picture is the real overview from
// overviews/<map>.png + .txt (converted from the stock .bmp: ZOOM / ORIGIN / ROTATED), drawn
// around the player and turned so the view direction points up, then the radar sprite (the green
// view cone) on top, and a dot for each living teammate.

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>
#include "platform/gamefs.h"
#include "render/sprite.h"
#include "stb_image.h"

namespace ui {

struct RadarDot {
    float x, y; // world position
};

class Radar {
public:
    // Half of the radar's width in world units: how much of the map is visible around you.
    static constexpr float kRange = 1100.f;

    void init(SDL_Renderer* r, const std::string& assets) {
        assets_ = assets;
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
              bool ct, const std::vector<RadarDot>& mates) {
        if (map != loadedMap_) {
            loadOverview(r, map);
        }
        const float scale = std::max(1.f, float(h) / 480.f);
        const float size = std::floor(128.f * scale), margin = std::floor(6.f * scale);
        const float cx = margin + size * .5f, cy = margin + size * .5f, rad = size * .5f;
        const float U = 2.f * kRange / size; // world units per radar pixel
        const float yaw = pyaw * 0.01745329252f;
        const float fx = std::cos(yaw), fy = std::sin(yaw);  // forward
        const float rx_ = std::sin(yaw), ry_ = -std::cos(yaw); // right
        (void)w;
        SDL_SetRenderScale(r, 1.f, 1.f);

        constexpr int kSeg = 48;
        std::vector<SDL_Vertex> fan;
        fan.reserve(kSeg + 1);
        auto vert = [&](float ox, float oy, bool tex, SDL_FColor col) {
            SDL_Vertex v{};
            v.position = {cx + ox, cy + oy};
            v.color = col;
            if (tex) {
                // radar offset (ox right, oy down) -> world offset -> overview pixel
                const float wx = px + (fx * -oy + rx_ * ox) * U, wy = py + (fy * -oy + ry_ * ox) * U;
                const float dx = wx - org_[0], dy = wy - org_[1], s = 8.f / zoom_;
                const float ipx = rotated_ ? 512.f + dx / s : 512.f - dy / s;
                const float ipy = rotated_ ? 384.f - dy / s : 384.f - dx / s;
                v.tex_coord = {ipx / 1024.f, ipy / 768.f};
            }
            return v;
        };
        auto drawDisc = [&](SDL_Texture* t, bool tex, SDL_FColor col) {
            fan.clear();
            fan.push_back(vert(0, 0, tex, col));
            for (int i = 0; i < kSeg; ++i) {
                const float a = float(i) / kSeg * 6.2831853f;
                fan.push_back(vert(std::cos(a) * rad, std::sin(a) * rad, tex, col));
            }
            std::vector<int> idx;
            for (int i = 0; i < kSeg; ++i) {
                idx.push_back(0);
                idx.push_back(1 + i);
                idx.push_back(1 + (i + 1) % kSeg);
            }
            SDL_RenderGeometry(r, t, fan.data(), int(fan.size()), idx.data(), int(idx.size()));
        };
        drawDisc(nullptr, false, SDL_FColor{0.f, 0.f, 0.f, .45f}); // dark backing
        if (tex_) {
            drawDisc(tex_, true, SDL_FColor{1.f, 1.f, 1.f, .9f});
        }
        if (frame_) { // the green view cone / cross lines
            const SDL_FRect dst{cx - rad, cy - rad, size, size};
            SDL_SetTextureAlphaMod(frame_, 150);
            SDL_RenderTexture(r, frame_, nullptr, &dst);
        }
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        const float dot = std::max(3.f, std::floor(3.f * scale));
        const Uint8 cr = ct ? 90 : 255, cg = ct ? 150 : 70, cb = ct ? 255 : 70;
        for (const RadarDot& m : mates) {
            const float dx = m.x - px, dy = m.y - py;
            float ox = (dx * rx_ + dy * ry_) / U, oy = -(dx * fx + dy * fy) / U;
            const float len = std::hypot(ox, oy), lim = rad - dot;
            if (len > lim) { // out of range: stays on the rim
                ox *= lim / len;
                oy *= lim / len;
            }
            const SDL_FRect d{std::floor(cx + ox - dot * .5f), std::floor(cy + oy - dot * .5f), dot, dot};
            SDL_SetRenderDrawColor(r, cr, cg, cb, 255);
            SDL_RenderFillRect(r, &d);
        }
        const SDL_FRect me{std::floor(cx - dot * .5f), std::floor(cy - dot * .5f), dot, dot};
        SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
        SDL_RenderFillRect(r, &me);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    }

private:
    void loadOverview(SDL_Renderer* r, const std::string& map) {
        loadedMap_ = map;
        if (tex_) {
            SDL_DestroyTexture(tex_);
            tex_ = nullptr;
        }
        zoom_ = 1.f;
        org_[0] = org_[1] = 0.f;
        rotated_ = false;
        size_t n = 0;
        void* t = gfs::load((assets_ + "overviews/" + map + ".txt").c_str(), &n);
        if (!t) {
            return; // no overview for this map: only the dots and cone are drawn
        }
        std::istringstream in(std::string(static_cast<const char*>(t), n));
        SDL_free(t);
        std::string key;
        while (in >> key) {
            if (key == "ZOOM") {
                in >> zoom_;
            } else if (key == "ORIGIN") {
                float z;
                in >> org_[0] >> org_[1] >> z;
            } else if (key == "ROTATED") {
                int v = 0;
                in >> v;
                rotated_ = v != 0;
            } else if (key == "layer" || key == "decals") {
                break; // only the global block matters
            }
        }
        if (zoom_ <= 0.f) {
            zoom_ = 1.f;
        }
        void* d = gfs::load((assets_ + "overviews/" + map + ".png").c_str(), &n);
        if (!d) {
            return;
        }
        int tw, th, ch;
        unsigned char* px = stbi_load_from_memory((const unsigned char*)d, int(n), &tw, &th, &ch, 4);
        SDL_free(d);
        if (!px) {
            return;
        }
        for (int i = 0; i < tw * th; ++i) { // the stock overviews use pure green as "no map here"
            unsigned char* p = px + i * 4;
            if (p[0] < 60 && p[1] > 200 && p[2] < 60) {
                p[0] = p[1] = p[2] = p[3] = 0;
            }
        }
        tex_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, tw, th);
        if (tex_) {
            SDL_UpdateTexture(tex_, nullptr, px, tw * 4);
            SDL_SetTextureBlendMode(tex_, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(tex_, SDL_SCALEMODE_LINEAR);
        }
        stbi_image_free(px);
    }

    std::string assets_, loadedMap_;
    SDL_Texture* frame_ = nullptr;
    SDL_Texture* tex_ = nullptr;
    float zoom_ = 1.f, org_[2] = {0.f, 0.f};
    bool rotated_ = false;
};

} // namespace ui
