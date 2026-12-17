#include "map/map.h"
#include <algorithm>
#include <cmath>

namespace map {

namespace {
constexpr float kLux = 16.f;
constexpr float kMaxSteps = 62.f;
} // namespace

uint32_t buildLightFrames(const std::vector<Tri>& tris, std::vector<TriLM>& out) {
    out.clear();
    out.reserve(tris.size());
    uint32_t total = 0;
    for (const Tri& t : tris) {
        TriLM f{};

        int best = 0;
        float bl = -1.f;
        for (int i = 0; i < 3; ++i) {
            const float* a = t.p[i];
            const float* b = t.p[(i + 1) % 3];
            float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
            float l = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            if (l > bl) {
                bl = l;
                best = i;
            }
        }
        const float* a = t.p[best];
        const float* b = t.p[(best + 1) % 3];
        float l = std::sqrt(bl);
        for (int k = 0; k < 3; ++k) {
            f.s[k] = (b[k] - a[k]) / l;
        }
        f.t[0] = t.n[1] * f.s[2] - t.n[2] * f.s[1];
        f.t[1] = t.n[2] * f.s[0] - t.n[0] * f.s[2];
        f.t[2] = t.n[0] * f.s[1] - t.n[1] * f.s[0];
        for (int k = 0; k < 3; ++k) {
            f.o[k] = t.p[0][k];
        }
        float smin = 1e30f, smax = -1e30f, tmin = 1e30f, tmax = -1e30f;
        for (int v = 0; v < 3; ++v) {
            float d[3] = {t.p[v][0] - f.o[0], t.p[v][1] - f.o[1], t.p[v][2] - f.o[2]};
            float ss = d[0] * f.s[0] + d[1] * f.s[1] + d[2] * f.s[2],
                  tt = d[0] * f.t[0] + d[1] * f.t[1] + d[2] * f.t[2];
            smin = std::min(smin, ss);
            smax = std::max(smax, ss);
            tmin = std::min(tmin, tt);
            tmax = std::max(tmax, tt);
        }
        const float ext = std::max(smax - smin, tmax - tmin);
        f.lux = std::max(kLux, ext / kMaxSteps);
        f.smin = smin;
        f.tmin = tmin;
        f.w = std::max(2, int(std::floor((smax - smin) / f.lux)) + 2);
        f.h = std::max(2, int(std::floor((tmax - tmin) / f.lux)) + 2);
        f.off = total;
        total += 2u * uint32_t(f.w) * uint32_t(f.h);
        out.push_back(f);
    }
    return total;
}

} // namespace map
