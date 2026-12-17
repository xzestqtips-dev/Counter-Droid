#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <string>
#include "render/sprite.h"

struct DamageIndicator {
    SDL_Texture* tex[4] = {};
    float fw[4] = {}, fh[4] = {}, a[4] = {};

    void init(SDL_Renderer* r, const std::string& assets) {
        spr::Sprite s;
        std::string err;
        if (!s.load(assets + "sprites/640_pain.spr", &err) || s.frames.size() < 4) {
            SDL_Log("pain sprite: %s", err.c_str());
            return;
        }
        for (int i = 0; i < 4; ++i) {
            const spr::Frame& f = s.frames[i];
            tex[i] =
                SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, f.w, f.h);
            if (!tex[i]) {
                continue;
            }
            SDL_UpdateTexture(tex[i], nullptr, f.rgba.data(), f.w * 4);
            SDL_SetTextureBlendMode(tex[i], SDL_BLENDMODE_ADD);
            fw[i] = float(f.w);
            fh[i] = float(f.h);
        }
    }

    void hurt(float fromX, float fromY, float selfX, float selfY, float yaw) {
        const float dx = fromX - selfX, dy = fromY - selfY, len = std::sqrt(dx * dx + dy * dy);
        if (len <= 50.f) {
            for (float& v : a) {
                v = 1.f;
            }
            return;
        }
        const float c = std::cos(yaw * 0.0174533f), s = std::sin(yaw * 0.0174533f);
        const float f = (dx * c + dy * s) / len, r = (dx * s - dy * c) / len;
        if (f > 0.3f) {
            a[0] = 1.f;
        }
        if (r > 0.3f) {
            a[1] = 1.f;
        }
        if (f < -0.3f) {
            a[2] = 1.f;
        }
        if (r < -0.3f) {
            a[3] = 1.f;
        }
    }

    void draw(SDL_Renderer* r, int w, int h, float dt) {
        const float k = float(h) / 480.f;
        const float ox[4] = {-.5f, 2.f, -.5f, -3.f}, oy[4] = {-3.f, -.5f, 2.f, -.5f};
        for (int i = 0; i < 4; ++i) {
            if (!tex[i] || a[i] <= 0.f) {
                continue;
            }
            SDL_SetTextureAlphaModFloat(tex[i], a[i]);
            const SDL_FRect d{w * .5f + ox[i] * fw[i] * k, h * .5f + oy[i] * fh[i] * k, fw[i] * k,
                              fh[i] * k};
            SDL_RenderTexture(r, tex[i], nullptr, &d);
            a[i] = std::max(0.f, a[i] - dt * 2.f);
        }
    }

    void shutdown() {
        for (auto*& t : tex) {
            if (t) {
                SDL_DestroyTexture(t);
            }
            t = nullptr;
        }
    }
};
