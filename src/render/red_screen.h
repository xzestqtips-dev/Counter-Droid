#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <vector>

struct RedScreen {
    static constexpr float kFullAt = 70.f;
    static constexpr float kGrace = 1.5f;
    static constexpr float kFade = 0.14f;
    static constexpr float kMaxAlpha = 0.6f;
    SDL_Texture* vig = nullptr;
    float level = 0.f, sinceHit = 99.f;
    int lastHealth = -1;

    void init(SDL_Renderer* r) {
        const int n = 128;
        std::vector<uint8_t> px(size_t(n) * n * 4);
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                const float dx = (x + .5f) / n * 2.f - 1.f, dy = (y + .5f) / n * 2.f - 1.f;
                const float d = std::min(1.f, std::sqrt(dx * dx + dy * dy) / 1.2f);
                const float a = std::clamp((d - .25f) / .75f, 0.f, 1.f);
                uint8_t* p = &px[(size_t(y) * n + x) * 4];
                p[0] = 190;
                p[1] = 0;
                p[2] = 0;
                p[3] = uint8_t(255.f * (.15f + .85f * a * a));
            }
        }
        vig = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, n, n);
        if (!vig) {
            return;
        }
        SDL_UpdateTexture(vig, nullptr, px.data(), n * 4);
        SDL_SetTextureBlendMode(vig, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(vig, SDL_SCALEMODE_LINEAR);
    }

    void hit(int damage) {
        if (damage > 0) {
            level = std::min(1.f, level + damage / kFullAt);
            sinceHit = 0.f;
        }
    }

    void track(int health) {
        if (lastHealth >= 0) {
            if (health < lastHealth) {
                hit(lastHealth - health);
            } else if (health > lastHealth + 20) {
                level = 0.f;
            }
        }
        lastHealth = health;
    }

    void draw(SDL_Renderer* r, int w, int h, float dt) {
        sinceHit += dt;
        if (sinceHit > kGrace) {
            level = std::max(0.f, level - kFade * dt);
        }
        if (level <= 0.f || !vig) {
            return;
        }
        const float a = level * kMaxAlpha;
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 190, 0, 0, uint8_t(255.f * a * 0.28f));
        const SDL_FRect all{0, 0, float(w), float(h)};
        SDL_RenderFillRect(r, &all);
        SDL_SetTextureAlphaModFloat(vig, a);
        SDL_RenderTexture(r, vig, nullptr, &all);
    }

    void shutdown() {
        if (vig) {
            SDL_DestroyTexture(vig);
        }
        vig = nullptr;
    }
};
