#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "render/sprite.h"

struct GameHud {
    SDL_Texture* tex = nullptr;
    float roundTime = 0.f, k = 1.f, stretch = 1.f;

    bool showMoney = true;
    bool showClock = false;

    int last[4] = {-1, -1, -1, -1};
    float fade[4] = {};
    int lastMoney = -1, moneyDelta = 0;
    float deltaT = 0.f;

    void tint(int a, bool red = false) {
        SDL_SetTextureColorMod(tex, Uint8(255 * a / 255), Uint8((red ? 0 : 160) * a / 255), 0);
        cur = a;
    }

    int cur = 100;

    void init(SDL_Renderer* r, const std::string& assets) {
        spr::Sprite s;
        std::string err;
        if (!s.load(assets + "sprites/640hud7.spr", &err) || s.frames.empty()) {
            SDL_Log("hud: %s", err.c_str());
            return;
        }
        const spr::Frame& f = s.frames[0];
        tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, f.w, f.h);
        if (!tex) {
            return;
        }
        SDL_UpdateTexture(tex, nullptr, f.rgba.data(), f.w * 4);
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_ADD);
    }

    void blit(SDL_Renderer* r, float sx, float sy, float sw, float sh, float x, float y) {
        const SDL_FRect s{sx, sy, sw, sh}, d{x * k * stretch, y * k, sw * k * stretch, sh * k};
        SDL_RenderTexture(r, tex, &s, &d);
    }

    void number(SDL_Renderer* r, int v, float xr, float y, int minDigits = 1) {
        static const float nx[10] = {0, 23, 47, 70, 95, 119, 144, 169, 192, 216};
        v = std::max(0, v);
        for (int n = 0; n < minDigits || v > 0; ++n, v /= 10) {
            xr -= 20;
            blit(r, nx[v % 10], 0, 20, 25, xr, y);
        }
    }

    void draw(SDL_Renderer* r, int w, int h, float dt, int health, int armor, bool helmet,
              int money, int clip, int reserve) {
        if (!tex) {
            return;
        }
        k = float(h) / 480.f;
        const float W = float(w) / (k * stretch), y = 443.f;
        const int now[4] = {health, armor, money, clip};
        const float len[4] = {5.f, 5.f, 5.f, 10.f};
        for (int i = 0; i < 4; ++i) {
            fade[i] = std::max(0.f, fade[i] - dt);
            if (last[i] != -1 && now[i] != last[i]) {
                fade[i] = len[i];
            }
            last[i] = now[i];
        }
        if (lastMoney != -1 && money != lastMoney) {
            moneyDelta = money - lastMoney;
            deltaT = 3.f;
        }
        lastMoney = money;
        deltaT = std::max(0.f, deltaT - dt);
        const int hpA = health <= 15 ? 255 : 100 + int(fade[0] / 5.f * 128.f);
        tint(hpA, health <= 25);
        blit(r, 48, 25, 24, 24, 10, y);
        number(r, health, 98, y);
        tint(100 + int(fade[1] / 5.f * 128.f));
        const float ax = W * .2f;
        if (helmet) {
            blit(r, armor > 0 ? 0.f : 24.f, 124, 24, 24, ax, y);
        } else {
            blit(r, armor > 0 ? 0.f : 24.f, 25, 24, 24, ax, y);
        }
        number(r, armor, ax + 88, y);
        if (showClock) {
            tint(100);
            const int t = int(std::max(0.f, roundTime));
            const float cx = W * .5f;
            blit(r, 144, 72, 24, 24, cx - 52, y);
            number(r, t / 60, cx - 2, y);
            number(r, t % 60, cx + 50, y, 2);
            SDL_SetRenderDrawColor(r, Uint8(cur), Uint8(160 * cur / 255), 0, 255);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
            for (float dy : {7.f, 16.f}) {
                const SDL_FRect dot{(cx + 2) * k * stretch, (y + dy) * k, 3 * k * stretch, 3 * k};
                SDL_RenderFillRect(r, &dot);
            }
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        }
        if (showMoney) {
            tint(100 + int(fade[2] / 5.f * 155.f));
            blit(r, 192, 25, 18, 25, W - 128, y - 34);
            number(r, money, W - 10, y - 34);
            if (deltaT > 0.f && moneyDelta != 0) {
                char mb[16];
                std::snprintf(mb, sizeof mb, "%c$%d", moneyDelta > 0 ? '+' : '-', std::abs(moneyDelta));
                float osx = 1.f, osy = 1.f;
                SDL_GetRenderScale(r, &osx, &osy);
                SDL_SetRenderScale(r, 2.f, 2.f);
                if (moneyDelta > 0) {
                    SDL_SetRenderDrawColor(r, 0, 255, 0, 255);
                } else {
                    SDL_SetRenderDrawColor(r, 255, 0, 0, 255);
                }
                SDL_RenderDebugText(r, (W - 128) * k * stretch / 2.f, (y - 62.f) * k / 2.f, mb);
                SDL_SetRenderScale(r, osx, osy);
            }
        }
        if (clip >= 0) {
            tint(std::max(100, int(fade[3] * 20.f)));
            number(r, clip, W - 84, y);
            blit(r, 240, 0, 2, 25, W - 77, y);
            number(r, reserve, W - 10, y);
        }
    }

    void shutdown() {
        if (tex) {
            SDL_DestroyTexture(tex);
        }
        tex = nullptr;
    }
};
