#pragma once
// Small CPU triangle rasterizer with a real per-pixel z-buffer (no SDL). Used for the first-person viewmodel and the debug
// model viewer, which used to paint far -> near through SDL_RenderGeometry and could sort thin geometry wrongly.
//
//   * perspective-correct u, v and brightness, bilinear texel sampling (clamped, like the GPU path), alpha test at 128 on the filtered alpha (masked textures)
//   * additive triangles blend into the colour buffer without writing depth; draw them after the opaque ones
//   * the colour buffer is premultiplied RGBA8 (byte order R,G,B,A) with a 2 px transparent apron right and below the content,
//     so a linearly filtered upscale never picks up stale texels; composite it with a premultiplied blend (see zlayer.h)
#include <cstdint>
#include <vector>

namespace zr {

struct Vert { float x, y, w, u, v, s; };   // x, y: pixels in view space; w: view depth (> 0); u, v: 0..1; s: brightness
struct Tex { const uint8_t* rgba = nullptr; int w = 0, h = 0; bool additive = false; };

class Target {
public:
    // Region (rx, ry, rw, rh) of the view in full-resolution pixels, rendered at `scale` (<= 1 saves fill rate). Clears colour + depth.
    void begin(int rx, int ry, int rw, int rh, float scale);
    void setTint(float r, float g, float b) { tint_[0] = r; tint_[1] = g; tint_[2] = b; }   // multiplies the texel colour
    void tri(const Vert& a, const Vert& b, const Vert& c, const Tex& tex);                 // either winding, no culling

    const uint8_t* pixels() const { return color_.data(); }
    int bufW() const { return bw_; }  int bufH() const { return bh_; }   // allocated size, apron included
    int contentW() const { return cw_; }  int contentH() const { return ch_; }
    int regionX() const { return rx_; }  int regionY() const { return ry_; }
    int regionW() const { return rw_; }  int regionH() const { return rh_; }
private:
    std::vector<uint8_t> color_;
    std::vector<float> depth_;                  // 1 / w, larger = nearer, 0 = empty
    int rx_ = 0, ry_ = 0, rw_ = 0, rh_ = 0, cw_ = 0, ch_ = 0, bw_ = 0, bh_ = 0;
    float scale_ = 1.f, tint_[3] = {1.f, 1.f, 1.f};
};

} // namespace zr
