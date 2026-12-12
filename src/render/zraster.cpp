#include "render/zraster.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace zr {

void Target::begin(int rx, int ry, int rw, int rh, float scale) {
    rx_ = rx; ry_ = ry; rw_ = std::max(rw, 1); rh_ = std::max(rh, 1);
    scale_ = scale > 0.f ? scale : 1.f;
    cw_ = std::max(1, int(std::ceil(rw_ * scale_))); ch_ = std::max(1, int(std::ceil(rh_ * scale_)));
    bw_ = cw_ + 2; bh_ = ch_ + 2;
    color_.assign(size_t(bw_) * bh_ * 4, 0);
    depth_.assign(size_t(bw_) * bh_, 0.f);
}

void Target::tri(const Vert& A, const Vert& B, const Vert& C, const Tex& t) {
    if (!t.rgba || t.w <= 0 || t.h <= 0 || cw_ <= 0) return;
    if (!(A.w > 0.f && B.w > 0.f && C.w > 0.f)) return;
    const float ax = (A.x - rx_) * scale_, ay = (A.y - ry_) * scale_;
    const float bx = (B.x - rx_) * scale_, by = (B.y - ry_) * scale_;
    const float cx = (C.x - rx_) * scale_, cy = (C.y - ry_) * scale_;
    const float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (std::fabs(area) < 1e-6f) return;
    const int x0 = std::max(0, int(std::floor(std::min({ax, bx, cx}))));
    const int x1 = std::min(cw_ - 1, int(std::ceil(std::max({ax, bx, cx}))));
    const int y0 = std::max(0, int(std::floor(std::min({ay, by, cy}))));
    const int y1 = std::min(ch_ - 1, int(std::ceil(std::max({ay, by, cy}))));
    if (x0 > x1 || y0 > y1) return;

    const float inv = 1.f / area;
    // Barycentric weights (sum to 1): w0 for A, w1 for B, w2 for C, stepped incrementally along x and y.
    const float dx0 = -(cy - by) * inv, dy0 = (cx - bx) * inv;
    const float dx1 = -(ay - cy) * inv, dy1 = (ax - cx) * inv;
    const float dx2 = -(by - ay) * inv, dy2 = (bx - ax) * inv;
    const float px = x0 + 0.5f, py = y0 + 0.5f;
    float r0 = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * inv;
    float r1 = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * inv;
    float r2 = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * inv;

    const float iwA = 1.f / A.w, iwB = 1.f / B.w, iwC = 1.f / C.w;
    const float uA = A.u * iwA, uB = B.u * iwB, uC = C.u * iwC;
    const float vA = A.v * iwA, vB = B.v * iwB, vC = C.v * iwC;
    const float sA = A.s * iwA, sB = B.s * iwB, sC = C.s * iwC;
    const float fw = float(t.w), fh = float(t.h);
    const float eps = -1e-4f;

    for (int y = y0; y <= y1; ++y, r0 += dy0, r1 += dy1, r2 += dy2) {
        float l0 = r0, l1 = r1, l2 = r2;
        uint8_t* row = &color_[size_t(y) * bw_ * 4];
        float* drow = &depth_[size_t(y) * bw_];
        for (int x = x0; x <= x1; ++x, l0 += dx0, l1 += dx1, l2 += dx2) {
            if (l0 < eps || l1 < eps || l2 < eps) continue;
            const float iw = l0 * iwA + l1 * iwB + l2 * iwC;
            if (iw <= drow[x]) continue;
            const float rw = 1.f / iw;
            // bilinear, clamped (the GPU path's GL_LINEAR + CLAMP_TO_EDGE). Colour is weighted by alpha so a masked texture's
            // transparent texels (palette blue) do not bleed into the edge; the alpha test then runs on the filtered alpha.
            const float fu = (l0 * uA + l1 * uB + l2 * uC) * rw * fw - 0.5f;
            const float fv = (l0 * vA + l1 * vB + l2 * vC) * rw * fh - 0.5f;
            const float flu = std::floor(fu), flv = std::floor(fv);
            const float ax1 = fu - flu, ay1 = fv - flv;
            int tx0 = int(flu), ty0 = int(flv), tx1 = tx0 + 1, ty1 = ty0 + 1;
            tx0 = tx0 < 0 ? 0 : (tx0 >= t.w ? t.w - 1 : tx0); tx1 = tx1 < 0 ? 0 : (tx1 >= t.w ? t.w - 1 : tx1);
            ty0 = ty0 < 0 ? 0 : (ty0 >= t.h ? t.h - 1 : ty0); ty1 = ty1 < 0 ? 0 : (ty1 >= t.h ? t.h - 1 : ty1);
            const uint8_t* q00 = t.rgba + (size_t(ty0) * t.w + tx0) * 4; const uint8_t* q10 = t.rgba + (size_t(ty0) * t.w + tx1) * 4;
            const uint8_t* q01 = t.rgba + (size_t(ty1) * t.w + tx0) * 4; const uint8_t* q11 = t.rgba + (size_t(ty1) * t.w + tx1) * 4;
            const float w00 = (1.f - ax1) * (1.f - ay1) * q00[3], w10 = ax1 * (1.f - ay1) * q10[3];
            const float w01 = (1.f - ax1) * ay1 * q01[3], w11 = ax1 * ay1 * q11[3];
            const float wsum = w00 + w10 + w01 + w11;
            if (wsum < 128.f) continue;                                      // filtered alpha below the test: masked texel
            const float iws = 1.f / wsum;
            float pc[3];
            for (int k = 0; k < 3; ++k) pc[k] = (q00[k] * w00 + q10[k] * w10 + q01[k] * w01 + q11[k] * w11) * iws;
            const float s = (l0 * sA + l1 * sB + l2 * sC) * rw;
            const float fr = std::min(255.f, pc[0] * s * tint_[0]);
            const float fg = std::min(255.f, pc[1] * s * tint_[1]);
            const float fb = std::min(255.f, pc[2] * s * tint_[2]);
            uint8_t* o = row + x * 4;
            if (t.additive) {                                               // premultiplied add, no depth write
                const int r = std::min(255, o[0] + int(fr)), g = std::min(255, o[1] + int(fg)), b = std::min(255, o[2] + int(fb));
                o[0] = uint8_t(r); o[1] = uint8_t(g); o[2] = uint8_t(b);
                o[3] = uint8_t(std::max<int>(o[3], std::max(int(fr), std::max(int(fg), int(fb)))));
            } else {
                o[0] = uint8_t(fr); o[1] = uint8_t(fg); o[2] = uint8_t(fb); o[3] = 255;
                drow[x] = iw;
            }
        }
    }
}

} // namespace zr
