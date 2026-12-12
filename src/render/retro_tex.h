#pragma once
// GoldSrc-style texture limits, applied once when a texture is loaded:
//   * at most 128 x 128: bigger images are box-filtered down by powers of two (UVs are normalised, so nothing else changes)
//   * RGB565: every channel is cut to 5 / 6 / 5 bits and expanded back by bit replication (the slightly green, limited palette look)
// Sampling is bilinear with no mipmaps (see gpu_world.cpp makeTex). CS16_RETRO_TEX=0 turns all of it off; CS16_RETRO_MAX=<n> changes the 128 limit.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>
namespace retro {
inline bool enabled() { static const bool on = [] { const char* e = std::getenv("CS16_RETRO_TEX"); return !(e && e[0] == '0'); }(); return on; }
inline int maxDim() { static const int m = [] { const char* e = std::getenv("CS16_RETRO_MAX"); const int v = e ? std::atoi(e) : 128; return v >= 8 ? v : 128; }(); return m; }
inline void quantize565(std::vector<uint8_t>& rgba) {
    for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
        const int r = rgba[i] >> 3, g = rgba[i + 1] >> 2, b = rgba[i + 2] >> 3;
        rgba[i] = uint8_t((r << 3) | (r >> 2)); rgba[i + 1] = uint8_t((g << 2) | (g >> 4)); rgba[i + 2] = uint8_t((b << 3) | (b >> 2));
    }
}
// Halves the image until both sides are <= maxDim (2x2 box average, alpha averaged too). Odd sizes keep their last row / column.
inline void shrink(std::vector<uint8_t>& rgba, int& w, int& h) {
    const int lim = maxDim();
    while ((w > lim || h > lim) && w >= 2 && h >= 2) {
        const int nw = w / 2, nh = h / 2;
        std::vector<uint8_t> o(size_t(nw) * nh * 4);
        for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x) for (int c = 0; c < 4; ++c) {
            const int s = rgba[(size_t(2 * y) * w + 2 * x) * 4 + c] + rgba[(size_t(2 * y) * w + 2 * x + 1) * 4 + c]
                        + rgba[(size_t(2 * y + 1) * w + 2 * x) * 4 + c] + rgba[(size_t(2 * y + 1) * w + 2 * x + 1) * 4 + c];
            o[(size_t(y) * nw + x) * 4 + c] = uint8_t((s + 2) / 4);
        }
        rgba.swap(o); w = nw; h = nh;
    }
}
inline void apply(std::vector<uint8_t>& rgba, int& w, int& h) { if (!enabled()) return; shrink(rgba, w, h); quantize565(rgba); }
inline void applyNoResize(std::vector<uint8_t>& rgba) { if (enabled()) quantize565(rgba); }
}  // namespace retro
