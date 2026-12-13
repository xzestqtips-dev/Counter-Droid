#pragma once
// Software rasterizer for map geometry: perspective-correct textures, z-buffer, flat directional shading.
// No SDL dependency; the engine uploads Framebuffer::px to a streaming texture (SDL_PIXELFORMAT_RGBA32) and scales it
// up, and the viewmodel is drawn on top at full resolution. Same camera convention as viewmodel_math (GoldSrc angles).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "map/map.h"
#include "render/skybox.h"
#include "render/decal.h"
#include "render/puff.h"

namespace wr {

struct Framebuffer {
    int w = 0, h = 0;
    std::vector<uint32_t> px;        // RGBA bytes in memory order
    std::vector<float> invz;         // 1/depth, 0 = empty
    void resize(int W, int H) { if (W != w || H != h) { w = W; h = H; px.assign(size_t(W) * H, 0); invz.assign(size_t(W) * H, 0.f); } }
};

struct Camera { float eye[3]; float pitch, yaw, roll = 0; float fov = 90; };   // fov horizontal, degrees

// Look / tone controls, GoldSrc-style. Initialised once from the environment (CS16_LIGHTGAMMA, CS16_LIGHTBRIGHT, CS16_GAMMA,
// CS16_BRIGHT, CS16_CONTRAST, CS16_LIGHT=0 for r_fullbright) and editable at runtime through look().
//   lightGamma / lightBright  curve applied to the baked lightmaps (GoldSrc lightgamma 2.5: shadows stay readable)
//   gamma / bright / contrast final screen pass (identity at 1/1/1, then the pass is skipped)
// GoldSrc's lightmap byte -> screen multiplier (BuildGammaTable in the engine, as in Xash3D's gamma.c): the byte is decoded with
// the 2.2 monitor gamma, brightness lifts the dark end (the toe sits at 0.125 for brightness 0, 0.05 at brightness >= 1 ... default
// cvars lightgamma 2.5, brightness 1), then it is re-encoded with 1/lightgamma. 255 -> 1.0 (no overbright), so texture * this.
inline float goldsrcLight(int i, float lightGamma, float brightness) {
    lightGamma = std::min(3.f, std::max(1.8f, lightGamma)); brightness = std::min(10.f, std::max(0.f, brightness));
    const float g3 = brightness <= 0.f ? 0.125f : brightness > 1.f ? 0.05f : 0.125f - brightness * brightness * 0.075f;
    float f = std::pow(float(i) / 255.f, 2.2f);
    if (brightness > 1.f) f *= brightness;
    f = f <= g3 ? (f / g3) * 0.125f : 0.125f + ((f - g3) / (1.f - g3)) * 0.875f;
    return std::min(1.f, std::pow(std::min(1.f, f), 1.f / lightGamma));
}

struct Look { float lightGamma = 2.5f, lightBright = 1.f, gamma = 1.f, bright = 1.f, contrast = 1.f; bool lightmaps = true; };
Look& look();

// GoldSrc R_LightPoint: light multiplier (1 = neutral, same curve the world uses) at a world point, taken from the lightmap of
// the surface directly below it. Used to light the first-person weapon. Returns false when there is no lightmap / no floor below.
bool lightAtPoint(const map::Map& m, const float p[3], float rgb[3]);

struct Stats { int trisIn = 0, trisDrawn = 0; };

// sky: optional cubemap drawn behind the map (falls back to the map's flat sky colour gradient when null / not ready).
// decals + decalTex: optional bullet holes, blended over the world before the sky and tone passes. A decal only shows on pixels
// whose depth matches its plane, so it is clipped to the surface it was shot into (no overhang past edges, none through walls).
Stats render(const map::Map& m, const Camera& cam, Framebuffer& fb, const Skybox* sky = nullptr,
             const std::vector<decal::Instance>* decals = nullptr, const decal::Textures* decalTex = nullptr,
             const std::vector<puff::Instance>* puffs = nullptr, const puff::Sprites* puffSpr = nullptr);

// CPU fallback muzzle-flash dlight: adds colour * (1 - dist / radius) to every pixel whose reconstructed world position lies inside the
// sphere (the same linear falloff and 0.35 + 0.65 * facing term as the GPU shader, the normal rebuilt from the depth buffer; no occlusion). Run it after the world and the player models.
void addDlight(Framebuffer& fb, const Camera& cam, const float pos[3], float radius, const float col[3]);

} // namespace wr
