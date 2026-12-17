#pragma once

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
    std::vector<uint32_t> px;
    std::vector<float> invz;

    void resize(int W, int H) {
        if (W != w || H != h) {
            w = W;
            h = H;
            px.assign(size_t(W) * H, 0);
            invz.assign(size_t(W) * H, 0.f);
        }
    }
};

struct Camera {
    float eye[3];
    float pitch, yaw, roll = 0;
    float fov = 90;
};

inline float goldsrcLight(int i, float lightGamma, float brightness) {
    lightGamma = std::min(3.f, std::max(1.8f, lightGamma));
    brightness = std::min(10.f, std::max(0.f, brightness));
    const float g3 = brightness <= 0.f  ? 0.125f
                     : brightness > 1.f ? 0.05f
                                        : 0.125f - brightness * brightness * 0.075f;
    float f = std::pow(float(i) / 255.f, 2.2f);
    if (brightness > 1.f) {
        f *= brightness;
    }
    f = f <= g3 ? (f / g3) * 0.125f : 0.125f + ((f - g3) / (1.f - g3)) * 0.875f;
    return std::min(1.f, std::pow(std::min(1.f, f), 1.f / lightGamma));
}

struct Look {
    float lightGamma = 2.5f, lightBright = 1.f, gamma = 1.f, bright = 1.f, contrast = 1.f;
    bool lightmaps = true;
};

Look &look();

bool lightAtPoint(const map::Map &m, const float p[3], float rgb[3]);

struct Stats {
    int trisIn = 0, trisDrawn = 0;
};

Stats render(const map::Map &m,
             const Camera &cam,
             Framebuffer &fb,
             const Skybox *sky = nullptr,
             const std::vector<decal::Instance> *decals = nullptr,
             const decal::Textures *decalTex = nullptr,
             const std::vector<puff::Instance> *puffs = nullptr,
             const puff::Sprites *puffSpr = nullptr);

void addDlight(
    Framebuffer &fb, const Camera &cam, const float pos[3], float radius, const float col[3]);

} // namespace wr
