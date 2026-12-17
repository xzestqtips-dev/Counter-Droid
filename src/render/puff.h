#pragma once

#include "render/sprite.h"

namespace puff {
constexpr int kVariants = 4;
constexpr int kMaxInstances = 420;

constexpr float kFps = 30.f;
constexpr float kScale = 0.5f;
constexpr float kPushOut = 8.f;
constexpr float kDrift = 10.f;
constexpr float kRise = 8.f;
constexpr int kBrightness = 128;

struct Instance {
    float pos[3];
    float vel[3];
    float age;
    int variant;
    float scale = 1.f, life = 1.f;
    bool dark = false;
    int fire = 0;
};

constexpr float kFireTint[3][3] = {{1.f, 1.f, 1.f}, {1.0f, 0.50f, 0.16f}, {1.0f, 0.88f, 0.55f}};
constexpr float kFireGain[3] = {kBrightness / 256.f, 1.9f, 2.4f};
constexpr float kDarkTint[3] = {0.13f, 0.135f, 0.15f};
constexpr float kDarkGain = 4.8f;
// Dark puffs closer than this fill the whole screen; the in-smoke overlay already hides the view.
constexpr float kDarkNearSkip = 40.f;

inline int frameOf(const Instance& p) {
    return int(p.age * kFps / (p.life > 0.01f ? p.life : 1.f));
}

struct Sprites {
    spr::Sprite s[kVariants];
};
} // namespace puff
