#pragma once
// Wall smoke puffs: sprites/wall_puff1..4.spr (additive, camera-facing), one per bullet impact on the world.
#include "render/sprite.h"

namespace puff {
constexpr int kVariants = 4;
constexpr int kMaxInstances = 420;      // oldest dropped first (bullet puffs, grenade blasts and smoke clouds share the list)
// Tuned by eye, not taken from the original client:
constexpr float kFps = 30.f;            // 30 frames -> one second
constexpr float kScale = 0.5f;          // 72 px frame -> 36 world units
constexpr float kPushOut = 8.f;         // start this far off the surface
constexpr float kDrift = 10.f;          // units/s away from the surface
constexpr float kRise = 8.f;            // units/s upwards
constexpr int kBrightness = 128;        // additive strength out of 256

// scale / life: grenade blasts and smoke use bigger, slower puffs (the 30 frames are stretched over `life` seconds, 1 = a bullet puff).
// dark: smoke grenade puffs, drawn with normal alpha blending as dark grey (coverage = the sprite's brightness) instead of additively, so they hide what is behind them.
// fire: 0 = plain smoke puff, 1 = orange fireball, 2 = hot yellow-white core (additive, tinted + boosted: HE blast). A negative age = not started yet (delay).
struct Instance { float pos[3]; float vel[3]; float age; int variant; float scale = 1.f, life = 1.f; bool dark = false; int fire = 0; };
constexpr float kFireTint[3][3] = {{1.f, 1.f, 1.f}, {1.0f, 0.50f, 0.16f}, {1.0f, 0.88f, 0.55f}};   // colour multiplier per fire kind
constexpr float kFireGain[3] = {kBrightness / 256.f, 1.9f, 2.4f};                                   // additive strength per fire kind
constexpr float kDarkTint[3] = {0.13f, 0.135f, 0.15f};   // colour of the smoke grenade cloud (0..1)
constexpr float kDarkGain = 3.2f;                         // sprite brightness -> opacity: higher = denser, harder to see through
inline int frameOf(const Instance& p) { return int(p.age * kFps / (p.life > 0.01f ? p.life : 1.f)); }
struct Sprites { spr::Sprite s[kVariants]; };    // an unloaded variant has no frames and is skipped
} // namespace puff
