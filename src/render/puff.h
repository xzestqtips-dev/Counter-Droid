#pragma once

#include "render/sprite.h"

namespace puff {
// Sprite table: variant index -> assets/cstrike/sprites/<name>.spr (real CS 1.6 effect sprites).
enum Variant {
    kWall = 0,       // wall_puff1..4  (bullet impacts)
    kSmoke = 4,      // black_smoke1..4 (smoke grenade, explosion smoke; alpha blended)
    kFireBig = 8,    // fexplo   (HE main fireball)
    kFire1 = 9,      // fexplo1  (HE second layer)
    kFire2 = 10,     // eexplo   (HE third layer)
    kRifleSmoke = 11, // rifle_smoke1..3
    kPistolSmoke = 14, // pistol_smoke1..2
    kSpark = 16,     // spark1      (metal impact sparks, additive)
    kRicho1 = 17,    // richo1      (ricochet flash)
    kRicho2 = 18,    // richo2      (ricochet streak, 15 frames)
    kSmokePuff = 19, // smokepuff   (flashbang burst, additive)
    kGasPuff = 20,   // gas_puff_01 (flashbang wisps, alpha blended)
    kSteam = 21,     // steam1      (vent / steam hits, alpha blended)
    kBloodSpray = 22, // bloodspray (hit spray, alpha tested, tinted red)
    kBloodDrop = 23,  // blood      (flying droplets, alpha tested, tinted red)
    kMuzzle1 = 24,   // muzzleflash1..3: third-person muzzle flashes (additive)
    kMuzzle2 = 25,
    kMuzzle3 = 26,
    kVariants = 27
};
constexpr int kWallVariants = 4, kSmokeVariants = 4;
constexpr const char* kFiles[kVariants] = {
    "wall_puff1",  "wall_puff2",    "wall_puff3",   "wall_puff4",    "black_smoke1", "black_smoke2",
    "black_smoke3", "black_smoke4", "fexplo",       "fexplo1",       "eexplo",       "rifle_smoke1",
    "rifle_smoke2", "rifle_smoke3", "pistol_smoke1", "pistol_smoke2",
    "spark1",     "richo1",       "richo2",      "smokepuff",   "gas_puff_01", "steam1",
    "bloodspray", "blood",     "muzzleflash1", "muzzleflash2", "muzzleflash3"};
constexpr int kMaxInstances = 520;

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
    float grav = 0.f; // downward acceleration (blood droplets)
};

// fire kinds: 0 wall puff, 1/2 tinted legacy fire, 3 = the sprite as authored (additive, full gain)
constexpr int kFireKinds = 4;
constexpr float kFireTint[kFireKinds][3] = {
    {1.f, 1.f, 1.f}, {1.0f, 0.50f, 0.16f}, {1.0f, 0.88f, 0.55f}, {1.f, 1.f, 1.f}};
constexpr float kFireGain[kFireKinds] = {kBrightness / 256.f, 1.9f, 2.4f, 1.f};
// Alpha-blended (INDEXALPHA) smoke sprites: colour = sprite * shade, alpha = sprite alpha * gain.
constexpr float kSmokeShade[3] = {0.78f, 0.79f, 0.80f};
constexpr float kSmokeAlpha = 0.9f;
// Alpha-tested blood sprites are grey: colour = grey * tint. Drawn with dark = true, fire = kBloodFire.
constexpr int kBloodFire = 4;
constexpr float kBloodTint[3] = {1.0f, 0.04f, 0.04f};
constexpr float kDarkTint[3] = {0.13f, 0.135f, 0.15f};
constexpr float kDarkGain = 4.8f;
// Dark puffs closer than this fill the whole screen; the in-smoke overlay already hides the view.
constexpr float kDarkNearSkip = 40.f;

// The sprite's whole animation plays over `life` seconds. -1 while the delay runs, >= nFrames when done.
inline int frameOf(const Instance& p, int nFrames) {
    if (p.age < 0.f) {
        return -1;
    }
    return int(p.age / (p.life > 0.01f ? p.life : 1.f) * float(nFrames));
}

struct Sprites {
    spr::Sprite s[kVariants];
};
} // namespace puff
