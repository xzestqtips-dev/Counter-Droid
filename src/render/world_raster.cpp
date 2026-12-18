#include "render/world_raster.h"
#include "render/viewmodel_math.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace wr {
namespace {
struct V {
    float x, y, z, u, v, ls, lt;
};

struct S {
    float sx, sy, iz, uz, vz, lz, mz;
};

struct Lm {
    const uint8_t* rgb;
    int w, h;
    const uint16_t* lut;
};

inline uint32_t pack(int r, int g, int b) {
    return uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | 0xFF000000u;
}

void raster(Framebuffer& fb, const S* s, const map::Texture& tx, float shade, const Lm* lm) {
    float minx = std::min({s[0].sx, s[1].sx, s[2].sx}),
          maxx = std::max({s[0].sx, s[1].sx, s[2].sx});
    float miny = std::min({s[0].sy, s[1].sy, s[2].sy}),
          maxy = std::max({s[0].sy, s[1].sy, s[2].sy});
    int x0 = std::max(0, int(std::floor(minx))), x1 = std::min(fb.w - 1, int(std::ceil(maxx)));
    int y0 = std::max(0, int(std::floor(miny))), y1 = std::min(fb.h - 1, int(std::ceil(maxy)));
    if (x0 > x1 || y0 > y1) {
        return;
    }
    float area =
        (s[1].sx - s[0].sx) * (s[2].sy - s[0].sy) - (s[1].sy - s[0].sy) * (s[2].sx - s[0].sx);
    if (std::fabs(area) < 1e-8f) {
        return;
    }
    const float ia = 1.f / area;
    const float A0 = (s[1].sy - s[2].sy) * ia;
    const float A1 = (s[2].sy - s[0].sy) * ia;
    const int sh = int(shade * 256);
    const int tw = tx.w, th = tx.h;
    const uint8_t* tp = tx.rgba.data();
    const bool masked = tx.masked;
    const float lwMax = lm ? lm->w - 1.001f : 0.f, lhMax = lm ? lm->h - 1.001f : 0.f;
    const bool potW = (tw & (tw - 1)) == 0, potH = (th & (th - 1)) == 0;
    auto ifloor = [](float f) {
        const int i = int(f);
        return i - (f < float(i));
    };
    for (int y = y0; y <= y1; ++y) {
        float py = y + 0.5f, px0 = x0 + 0.5f;
        float w0 = ((s[1].sx - px0) * (s[2].sy - py) - (s[1].sy - py) * (s[2].sx - px0)) * ia;
        float w1 = ((s[2].sx - px0) * (s[0].sy - py) - (s[2].sy - py) * (s[0].sx - px0)) * ia;
        uint32_t* row = &fb.px[size_t(y) * fb.w];
        float* zrow = &fb.invz[size_t(y) * fb.w];

        float lo = 0.f, hi = float(x1 - x0);
        auto narrow = [&](float w, float d) {
            if (d > 1e-12f) {
                lo = std::max(lo, -w / d - 2.f);
            } else if (d < -1e-12f) {
                hi = std::min(hi, -w / d + 2.f);
            }
        };
        narrow(w0, A0);
        narrow(w1, A1);
        narrow(1.f - w0 - w1, -A0 - A1);
        if (!(lo <= hi)) {
            continue;
        }
        const int first = int(lo), xa = x0 + first, xb = x0 + int(hi);
        w0 += A0 * first;
        w1 += A1 * first;
        for (int x = xa; x <= xb; ++x, w0 += A0, w1 += A1) {
            float w2 = 1.f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) {
                continue;
            }
            float iz = w0 * s[0].iz + w1 * s[1].iz + w2 * s[2].iz;
            if (iz <= zrow[x]) {
                continue;
            }
            float z = 1.f / iz;
            float u = (w0 * s[0].uz + w1 * s[1].uz + w2 * s[2].uz) * z;
            float v = (w0 * s[0].vz + w1 * s[1].vz + w2 * s[2].vz) * z;
            int tu = ifloor(u * tw);
            if (potW) {
                tu &= tw - 1;
            } else {
                tu %= tw;
                if (tu < 0) {
                    tu += tw;
                }
            }
            int tv = ifloor(v * th);
            if (potH) {
                tv &= th - 1;
            } else {
                tv %= th;
                if (tv < 0) {
                    tv += th;
                }
            }
            const uint8_t* t = tp + (size_t(tv) * tw + tu) * 4;
            if (masked && t[3] < 128) {
                continue;
            }
            zrow[x] = iz;
            if (lm) {
                float fs = (w0 * s[0].lz + w1 * s[1].lz + w2 * s[2].lz) * z,
                      ft = (w0 * s[0].mz + w1 * s[1].mz + w2 * s[2].mz) * z;
                fs = fs < 0.f ? 0.f : (fs > lwMax ? lwMax : fs);
                ft = ft < 0.f ? 0.f : (ft > lhMax ? lhMax : ft);
                int lx = int(fs), ly = int(ft), fx = int((fs - lx) * 256.f),
                    fy = int((ft - ly) * 256.f);
                const uint8_t* a = lm->rgb + (size_t(ly) * lm->w + lx) * 3;
                const uint8_t* b = a + 3;
                const uint8_t* c = a + size_t(lm->w) * 3;
                const uint8_t* d = c + 3;
                int M[3];
                for (int k = 0; k < 3; ++k) {
                    int top = lm->lut[a[k]] * (256 - fx) + lm->lut[b[k]] * fx,
                        bot = lm->lut[c[k]] * (256 - fx) + lm->lut[d[k]] * fx;
                    M[k] = (top * (256 - fy) + bot * fy) >> 16;
                }
                row[x] = pack(std::min(255, (t[0] * M[0]) >> 8), std::min(255, (t[1] * M[1]) >> 8),
                              std::min(255, (t[2] * M[2]) >> 8));
            } else {
                row[x] = pack((t[0] * sh) >> 8, (t[1] * sh) >> 8, (t[2] * sh) >> 8);
            }
        }
    }
}

float envf(const char* n, float d) {
    const char* e = std::getenv(n);
    return e && *e ? float(std::atof(e)) : d;
}

const uint16_t* lightLut(const Look& lk) {
    static uint16_t lut[256];
    static float lutG = -1.f, lutB = -1.f;
    if (lutG != lk.lightGamma || lutB != lk.lightBright) {
        lutG = lk.lightGamma;
        lutB = lk.lightBright;
        for (int i = 0; i < 256; ++i) {
            lut[i] = uint16_t(256.f * goldsrcLight(i, lk.lightGamma, lk.lightBright));
        }
    }
    return lut;
}

void drawDecals(const Camera& cam, Framebuffer& fb, const float f[3], const float r[3],
                const float u[3], float F, const std::vector<decal::Instance>& list,
                const decal::Textures& dt) {
    const float cx = fb.w * 0.5f, cy = fb.h * 0.5f, nearZ = 2.f, iF = 1.f / F;
    auto dot = [](const float* a, const float* b) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    };
    for (const decal::Instance& d : list) {
        const decal::Texture* tx = dt.slot(d.variant);
        if (!tx) {
            continue;
        }
        const float e[3] = {cam.eye[0] - d.pos[0], cam.eye[1] - d.pos[1], cam.eye[2] - d.pos[2]};
        if (dot(d.n, e) <= 0.01f) {
            continue;
        }

        const float ref[3] = {std::fabs(d.n[2]) > 0.9f ? 1.f : 0.f, 0.f,
                              std::fabs(d.n[2]) > 0.9f ? 0.f : 1.f};
        float T[3] = {ref[1] * d.n[2] - ref[2] * d.n[1], ref[2] * d.n[0] - ref[0] * d.n[2],
                      ref[0] * d.n[1] - ref[1] * d.n[0]};
        const float tl = std::sqrt(dot(T, T));
        if (tl < 1e-6f) {
            continue;
        }
        for (float& c : T) {
            c /= tl;
        }
        const float B0[3] = {d.n[1] * T[2] - d.n[2] * T[1], d.n[2] * T[0] - d.n[0] * T[2],
                             d.n[0] * T[1] - d.n[1] * T[0]};
        const float cr = std::cos(d.roll), sr = std::sin(d.roll);
        float Tr[3], Br[3];
        for (int i = 0; i < 3; ++i) {
            Tr[i] = T[i] * cr + B0[i] * sr;
            Br[i] = -T[i] * sr + B0[i] * cr;
        }
        const float hw = tx->w * decal::kUnitsPerTexel * 0.5f,
                    hh = tx->h * decal::kUnitsPerTexel * 0.5f;

        float minx = 1e30f, maxx = -1e30f, miny = 1e30f, maxy = -1e30f;
        bool behind = false, anyFront = false;
        float qx[4] = {}, qy[4] = {};
        for (int k = 0; k < 4; ++k) {
            const float sa = (k & 1) ? hw : -hw, sb = (k & 2) ? hh : -hh;
            float dv[3];
            for (int i = 0; i < 3; ++i) {
                dv[i] = -e[i] + Tr[i] * sa + Br[i] * sb;
            }
            const float xc = dot(f, dv);
            if (xc < nearZ) {
                behind = true;
                continue;
            }
            anyFront = true;
            const float sx = cx + dot(r, dv) * F / xc, sy = cy - dot(u, dv) * F / xc;
            qx[k] = sx;
            qy[k] = sy;
            minx = std::min(minx, sx);
            maxx = std::max(maxx, sx);
            miny = std::min(miny, sy);
            maxy = std::max(maxy, sy);
        }
        if (!anyFront) {
            continue;
        }
        int x0 = 0, x1 = fb.w - 1, y0 = 0, y1 = fb.h - 1;
        if (!behind) {
            x0 = std::max(0, int(std::floor(minx)));
            x1 = std::min(fb.w - 1, int(std::ceil(maxx)));
            y0 = std::max(0, int(std::floor(miny)));
            y1 = std::min(fb.h - 1, int(std::ceil(maxy)));
        }
        if (x0 > x1 || y0 > y1) {
            continue;
        }

        const float nf = dot(d.n, f), nr = dot(d.n, r), nu = dot(d.n, u), ne = dot(d.n, e);
        const float Tf = dot(Tr, f), Trr = dot(Tr, r), Tu = dot(Tr, u), Te = dot(Tr, e);
        const float Bf = dot(Br, f), Brr = dot(Br, r), Bu = dot(Br, u), Be = dot(Br, e);
        const float invW = 1.f / (hw * 2.f), invH = 1.f / (hh * 2.f), ax0 = ((x0 + 0.5f) - cx) * iF;
        for (int y = y0; y <= y1; ++y) {
            const float by = (cy - (y + 0.5f)) * iF;
            const float* zrow = &fb.invz[size_t(y) * fb.w];
            uint32_t* row = &fb.px[size_t(y) * fb.w];

            int xa = x0, xb = x1;
            if (!behind) {
                static const int ord[4] = {0, 1, 3, 2};
                float lo = 1e30f, hi = -1e30f;
                const float py = y + 0.5f;
                for (int e2 = 0; e2 < 4; ++e2) {
                    const int i0 = ord[e2], i1 = ord[(e2 + 1) & 3];
                    if ((qy[i0] <= py) == (qy[i1] <= py)) {
                        continue;
                    }
                    const float xx = qx[i0] + (qx[i1] - qx[i0]) * (py - qy[i0]) / (qy[i1] - qy[i0]);
                    lo = std::min(lo, xx);
                    hi = std::max(hi, xx);
                }
                if (lo > hi) {
                    continue;
                }
                xa = std::max(x0, int(std::floor(lo - 0.5f)));
                xb = std::min(x1, int(std::ceil(hi - 0.5f)));
                if (xa > xb) {
                    continue;
                }
            }
            const float rowOff = float(xa - x0);
            float den = nf + nu * by + nr * (ax0 + rowOff * iF),
                  pa = Tf + Tu * by + Trr * (ax0 + rowOff * iF),
                  pb = Bf + Bu * by + Brr * (ax0 + rowOff * iF);
            const float dden = nr * iF, dpa = Trr * iF, dpb = Brr * iF;
            for (int x = xa; x <= xb; ++x, den += dden, pa += dpa, pb += dpb) {
                const float inv = zrow[x];
                if (inv <= 0.f || den >= -1e-5f) {
                    continue;
                }
                const float s = ne / -den;
                if (s < nearZ) {
                    continue;
                }
                const float q = s * inv;
                if (std::fabs(1.f - q) > inv * 0.5f + 0.004f * q) {
                    continue;
                }
                const float tu = (Te + s * pa) * invW + 0.5f, tv = 0.5f - (Be + s * pb) * invH;
                if (tu < 0.f || tu >= 1.f || tv < 0.f || tv >= 1.f) {
                    continue;
                }
                const uint8_t* t =
                    &tx->rgba[(size_t(int(tv * tx->h)) * tx->w + size_t(int(tu * tx->w))) * 4];
                const int al = t[3];
                if (al == 0) {
                    continue;
                }
                const uint32_t dst = row[x];
                const int dr = int(dst & 255), dg = int((dst >> 8) & 255),
                          db = int((dst >> 16) & 255);
                row[x] = pack(dr + (((t[0] - dr) * al) >> 8), dg + (((t[1] - dg) * al) >> 8),
                              db + (((t[2] - db) * al) >> 8));
            }
        }
    }
}

void drawPuffs(const Camera& cam, Framebuffer& fb, const float f[3], const float r[3],
               const float u[3], float F, const std::vector<puff::Instance>& list,
               const puff::Sprites& sp) {
    std::vector<int> tuTab;
    for (const puff::Instance& p : list) {
        const spr::Sprite& s = sp.s[unsigned(p.variant) % puff::kVariants];
        const int n = puff::frameOf(p, int(s.frames.size()));
        if (n < 0 || n >= int(s.frames.size())) {
            continue;
        }
        const spr::Frame& fr = s.frames[size_t(n)];
        float d[3];
        for (int i = 0; i < 3; ++i) {
            d[i] = p.pos[i] - cam.eye[i];
        }
        const float z = f[0] * d[0] + f[1] * d[1] + f[2] * d[2];
        if (z < (p.dark ? puff::kDarkNearSkip : 4.f)) {
            continue;
        }
        const float k = F / z * puff::kScale * p.scale, iz = 1.f / z;
        const float left =
            fb.w * 0.5f + (r[0] * d[0] + r[1] * d[1] + r[2] * d[2]) * F / z + fr.ox * k;
        const float top =
            fb.h * 0.5f - (u[0] * d[0] + u[1] * d[1] + u[2] * d[2]) * F / z - fr.oy * k;
        const int x0 = std::max(0, int(std::ceil(left - 0.5f))),
                  x1 = std::min(fb.w, int(std::ceil(left + fr.w * k - 0.5f)));
        const int y0 = std::max(0, int(std::ceil(top - 0.5f))),
                  y1 = std::min(fb.h, int(std::ceil(top + fr.h * k - 0.5f)));
        if (x1 <= x0 || y1 <= y0) {
            continue;
        }
        // Texel column per screen column: computed once per puff, not once per pixel.
        tuTab.resize(size_t(x1 - x0));
        for (int x = x0; x < x1; ++x) {
            tuTab[size_t(x - x0)] = std::min(fr.w - 1, std::max(0, int((x + 0.5f - left) / k)));
        }
        // Mode is constant for a puff, so it is resolved here and not in the pixel loop.
        const bool blood = p.dark && p.fire == puff::kBloodFire;
        const int mode = (blood || (p.dark && s.texFormat == spr::INDEXALPHA)) ? 1 : p.dark ? 2 : 0;
        const float aGain = blood ? 1.f : puff::kSmokeAlpha;
        const float* shade = blood ? puff::kBloodTint : puff::kSmokeShade;
        const int fk = int(unsigned(p.fire) % unsigned(puff::kFireKinds));
        const float gn = puff::kFireGain[fk] * 256.f;
        const float gr = gn * puff::kFireTint[fk][0], gg = gn * puff::kFireTint[fk][1],
                    gb = gn * puff::kFireTint[fk][2];
        const int tr = int(puff::kDarkTint[0] * 255), tg = int(puff::kDarkTint[1] * 255),
                  tb = int(puff::kDarkTint[2] * 255);
        for (int y = y0; y < y1; ++y) {
            const int tv = std::min(fr.h - 1, std::max(0, int((y + 0.5f - top) / k)));
            const uint8_t* trow = &fr.rgba[size_t(tv) * fr.w * 4];
            uint32_t* prow = &fb.px[size_t(y) * fb.w];
            const float* zrow = &fb.invz[size_t(y) * fb.w];
            for (int x = x0; x < x1; ++x) {
                if (zrow[x] > iz) {
                    continue;
                }
                const uint8_t* t = trow + size_t(tuTab[size_t(x - x0)]) * 4;
                const uint32_t c = prow[x];
                if (mode == 1) {
                    const int a = std::min(255, int(t[3] * aGain));
                    if (!a) {
                        continue;
                    }
                    prow[x] = pack(
                        (int(c & 255) * (255 - a) + int(t[0] * shade[0]) * a) / 255,
                        (int((c >> 8) & 255) * (255 - a) + int(t[1] * shade[1]) * a) / 255,
                        (int((c >> 16) & 255) * (255 - a) + int(t[2] * shade[2]) * a) / 255);
                } else if (mode == 2) {
                    const int a =
                        std::min(255, int(std::max({t[0], t[1], t[2]}) * puff::kDarkGain));
                    if (!a) {
                        continue;
                    }
                    prow[x] = pack((int(c & 255) * (255 - a) + tr * a) / 255,
                                   (int((c >> 8) & 255) * (255 - a) + tg * a) / 255,
                                   (int((c >> 16) & 255) * (255 - a) + tb * a) / 255);
                } else {
                    if (!(t[0] | t[1] | t[2])) {
                        continue;
                    }
                    prow[x] = pack(std::min(255, int(c & 255) + int(t[0] * gr) / 256),
                                   std::min(255, int((c >> 8) & 255) + int(t[1] * gg) / 256),
                                   std::min(255, int((c >> 16) & 255) + int(t[2] * gb) / 256));
                }
            }
        }
    }
}
} // namespace

Look& look() {
    static Look L = [] {
        Look l;
        l.lightGamma = envf("CS16_LIGHTGAMMA", l.lightGamma);
        l.lightBright = envf("CS16_LIGHTBRIGHT", l.lightBright);
        l.gamma = envf("CS16_GAMMA", l.gamma);
        l.bright = envf("CS16_BRIGHT", l.bright);
        l.contrast = envf("CS16_CONTRAST", l.contrast);
        l.lightmaps = envf("CS16_LIGHT", 1.f) != 0.f;
        return l;
    }();
    return L;
}

Stats render(const map::Map& m, const Camera& cam, Framebuffer& fb, const Skybox* skybox,
             const std::vector<decal::Instance>* decals, const decal::Textures* decalTex,
             const std::vector<puff::Instance>* puffs, const puff::Sprites* puffSpr) {
    Stats st;
    if (fb.w <= 0 || fb.h <= 0) {
        return st;
    }
    std::fill(fb.invz.begin(), fb.invz.end(), 0.f);
    const Look& lk = look();
    const uint16_t* lut = lightLut(lk);
    const bool useLm = lk.lightmaps && m.hasLightmaps();
    const uint8_t* lmData = m.lmData();
    const auto& frames = m.lmFrames();
    float f[3], r[3], u[3];
    vm::angleVectors(cam.pitch, cam.yaw, cam.roll, f, r, u);
    const float F = (fb.w * 0.5f) / std::tan(cam.fov * 0.5f * 0.01745329252f);
    const float cx = fb.w * 0.5f, cy = fb.h * 0.5f;
    const float nearZ = 2.f;
    const float L[3] = {0.42f, 0.30f, 0.86f};
    const float Ll = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    const auto& tex = m.textures();
    const auto& tris = m.tris();
    for (size_t ti = 0; ti < tris.size(); ++ti) {
        const map::Tri& t = tris[ti];
        ++st.trisIn;
        const map::TriLM* fr = useLm ? &frames[ti] : nullptr;
        V cv[3];
        bool allBehind = true;
        for (int k = 0; k < 3; ++k) {
            float d[3] = {t.p[k][0] - cam.eye[0], t.p[k][1] - cam.eye[1], t.p[k][2] - cam.eye[2]};
            cv[k].x = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
            cv[k].y = -(d[0] * r[0] + d[1] * r[1] + d[2] * r[2]);
            cv[k].z = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
            cv[k].u = t.uv[k][0];
            cv[k].v = t.uv[k][1];
            if (fr) {
                float w[3] = {t.p[k][0] - fr->o[0], t.p[k][1] - fr->o[1], t.p[k][2] - fr->o[2]};
                cv[k].ls =
                    ((w[0] * fr->s[0] + w[1] * fr->s[1] + w[2] * fr->s[2]) - fr->smin) / fr->lux;
                cv[k].lt =
                    ((w[0] * fr->t[0] + w[1] * fr->t[1] + w[2] * fr->t[2]) - fr->tmin) / fr->lux;
            } else {
                cv[k].ls = cv[k].lt = 0.f;
            }
            if (cv[k].x >= nearZ) {
                allBehind = false;
            }
        }
        if (allBehind) {
            continue;
        }

        auto out = [&](int axis, float sg) {
            for (int k = 0; k < 3; ++k) {
                float s = axis ? cv[k].z : cv[k].y;
                if (sg * s * F < (axis ? cy : cx) * cv[k].x) {
                    return false;
                }
            }
            return true;
        };
        if (out(0, 1) || out(0, -1) || out(1, 1) || out(1, -1)) {
            continue;
        }
        V poly[4];
        int n = 0;
        for (int k = 0; k < 3; ++k) {
            const V& a = cv[k];
            const V& b = cv[(k + 1) % 3];
            bool ain = a.x >= nearZ, bin = b.x >= nearZ;
            if (ain) {
                poly[n++] = a;
            }
            if (ain != bin) {
                float s = (nearZ - a.x) / (b.x - a.x);
                poly[n++] = {nearZ,
                             a.y + (b.y - a.y) * s,
                             a.z + (b.z - a.z) * s,
                             a.u + (b.u - a.u) * s,
                             a.v + (b.v - a.v) * s,
                             a.ls + (b.ls - a.ls) * s,
                             a.lt + (b.lt - a.lt) * s};
            }
        }
        if (n < 3) {
            continue;
        }

        float shade = 1.f;
        if (!fr) {
            float side = t.n[0] * (cam.eye[0] - t.p[0][0]) + t.n[1] * (cam.eye[1] - t.p[0][1]) +
                         t.n[2] * (cam.eye[2] - t.p[0][2]);
            float sg = side >= 0 ? 1.f : -1.f;
            float lit = sg * (t.n[0] * L[0] + t.n[1] * L[1] + t.n[2] * L[2]) / Ll;
            shade = 0.55f + 0.45f * std::max(0.f, lit);
        }
        S sv[4];
        for (int k = 0; k < n; ++k) {
            float iz = 1.f / poly[k].x;
            sv[k] = {cx - poly[k].y * F * iz, cy - poly[k].z * F * iz, iz,
                     poly[k].u * iz,          poly[k].v * iz,          poly[k].ls * iz,
                     poly[k].lt * iz};
        }
        const map::Texture& tx = tex[size_t(t.tex) < tex.size() ? size_t(t.tex) : 0];
        Lm lmv{};
        const Lm* lp = nullptr;
        if (fr) {
            const float side = t.n[0] * (cam.eye[0] - t.p[0][0]) +
                               t.n[1] * (cam.eye[1] - t.p[0][1]) +
                               t.n[2] * (cam.eye[2] - t.p[0][2]);
            const size_t off = size_t(fr->off) + (side < 0.f ? size_t(fr->w) * fr->h : 0);
            lmv = {lmData + off * 3, fr->w, fr->h, lut};
            lp = &lmv;
        }
        raster(fb, sv, tx, shade, lp);
        if (n == 4) {
            S q[3] = {sv[0], sv[2], sv[3]};
            raster(fb, q, tx, shade, lp);
        }
        ++st.trisDrawn;
    }
    if (decals && decalTex && decalTex->ready() && !decals->empty()) {
        drawDecals(cam, fb, f, r, u, F, *decals, *decalTex);
    }

    if (skybox && skybox->ready) {
        const float ix = 1.f / F;
        for (int y = 0; y < fb.h; ++y) {
            const float by = (cy - (y + 0.5f)) * ix;
            const float* zrow = &fb.invz[size_t(y) * fb.w];
            uint32_t* row = &fb.px[size_t(y) * fb.w];
            for (int x = 0; x < fb.w; ++x) {
                if (zrow[x] > 0.f) {
                    continue;
                }
                const float ax = ((x + 0.5f) - cx) * ix;
                row[x] = skybox->sample(f[0] + r[0] * ax + u[0] * by, f[1] + r[1] * ax + u[1] * by,
                                        f[2] + r[2] * ax + u[2] * by);
            }
        }
    } else {
        const uint8_t* sky = m.sky();
        for (int y = 0; y < fb.h; ++y) {
            float k = 0.75f + 0.25f * float(y) / fb.h;
            uint32_t c = pack(int(sky[0] * k), int(sky[1] * k), int(sky[2] * k));
            const float* zrow = &fb.invz[size_t(y) * fb.w];
            uint32_t* row = &fb.px[size_t(y) * fb.w];
            for (int x = 0; x < fb.w; ++x) {
                if (zrow[x] <= 0.f) {
                    row[x] = c;
                }
            }
        }
    }
    if (puffs && puffSpr) {
        drawPuffs(cam, fb, f, r, u, F, *puffs, *puffSpr);
    }

    if (lk.gamma != 1.f || lk.bright != 1.f || lk.contrast != 1.f) {
        uint8_t tone[256];
        for (int i = 0; i < 256; ++i) {
            float c = std::pow(i / 255.f, 1.f / std::max(0.1f, lk.gamma));
            c = ((c - 0.5f) * lk.contrast + 0.5f) * lk.bright;
            tone[i] = uint8_t(std::min(255.f, std::max(0.f, c * 255.f + 0.5f)));
        }
        for (uint32_t& p : fb.px) {
            p = (p & 0xFF000000u) | tone[p & 255] | (uint32_t(tone[(p >> 8) & 255]) << 8) |
                (uint32_t(tone[(p >> 16) & 255]) << 16);
        }
    }
    return st;
}

bool lightAtPoint(const map::Map& m, const float p[3], float rgb[3]) {
    const Look& lk = look();
    if (!lk.lightmaps || !m.hasLightmaps()) {
        return false;
    }
    const auto& tris = m.tris();
    const auto& frames = m.lmFrames();

    struct Grid {
        const void* key = nullptr;
        size_t n = 0;
        float x0 = 0, y0 = 0;
        int nx = 0, ny = 0;
        std::vector<uint32_t> start, items;
    };

    static Grid g;
    constexpr float kCell = 128.f;
    if (g.key != tris.data() || g.n != tris.size()) {
        g = Grid();
        g.key = tris.data();
        g.n = tris.size();
        g.x0 = m.mins()[0] - 1.f;
        g.y0 = m.mins()[1] - 1.f;
        g.nx = std::max(1, int((m.maxs()[0] - g.x0) / kCell) + 2);
        g.ny = std::max(1, int((m.maxs()[1] - g.y0) / kCell) + 2);
        std::vector<std::vector<uint32_t>> cells(size_t(g.nx) * g.ny);
        for (size_t i = 0; i < tris.size(); ++i) {
            const map::Tri& t = tris[i];
            if (!t.solid || std::fabs(t.n[2]) < 0.05f) {
                continue;
            }
            const float mnx = std::min({t.p[0][0], t.p[1][0], t.p[2][0]}),
                        mxx = std::max({t.p[0][0], t.p[1][0], t.p[2][0]});
            const float mny = std::min({t.p[0][1], t.p[1][1], t.p[2][1]}),
                        mxy = std::max({t.p[0][1], t.p[1][1], t.p[2][1]});
            const int cx0 = std::clamp(int((mnx - g.x0) / kCell), 0, g.nx - 1),
                      cx1 = std::clamp(int((mxx - g.x0) / kCell), 0, g.nx - 1);
            const int cy0 = std::clamp(int((mny - g.y0) / kCell), 0, g.ny - 1),
                      cy1 = std::clamp(int((mxy - g.y0) / kCell), 0, g.ny - 1);
            for (int cy = cy0; cy <= cy1; ++cy) {
                for (int cx = cx0; cx <= cx1; ++cx) {
                    cells[size_t(cy) * g.nx + cx].push_back(uint32_t(i));
                }
            }
        }
        g.start.resize(cells.size() + 1);
        for (size_t c = 0; c < cells.size(); ++c) {
            g.start[c] = uint32_t(g.items.size());
            g.items.insert(g.items.end(), cells[c].begin(), cells[c].end());
        }
        g.start[cells.size()] = uint32_t(g.items.size());
    }
    const int cx = int((p[0] - g.x0) / kCell), cy = int((p[1] - g.y0) / kCell);
    if (cx < 0 || cy < 0 || cx >= g.nx || cy >= g.ny) {
        return false;
    }
    const size_t cell = size_t(cy) * g.nx + cx;
    size_t best = size_t(-1);
    float bestZ = -1e30f;
    for (uint32_t gi = g.start[cell]; gi < g.start[cell + 1]; ++gi) {
        const size_t i = g.items[gi];
        const map::Tri& t = tris[i];
        if (!t.solid || std::fabs(t.n[2]) < 0.05f) {
            continue;
        }
        const float z =
            t.p[0][2] - (t.n[0] * (p[0] - t.p[0][0]) + t.n[1] * (p[1] - t.p[0][1])) / t.n[2];
        if (z > p[2] + 0.5f || z <= bestZ) {
            continue;
        }
        const float ax = t.p[1][0] - t.p[0][0], ay = t.p[1][1] - t.p[0][1],
                    bx = t.p[2][0] - t.p[0][0], by = t.p[2][1] - t.p[0][1];
        const float det = ax * by - ay * bx;
        if (std::fabs(det) < 1e-6f) {
            continue;
        }
        const float dx = p[0] - t.p[0][0], dy = p[1] - t.p[0][1];
        const float u = (dx * by - dy * bx) / det, v = (ax * dy - ay * dx) / det;
        if (u < 0.f || v < 0.f || u + v > 1.f) {
            continue;
        }
        best = i;
        bestZ = z;
    }
    if (best == size_t(-1)) {
        return false;
    }
    const map::Tri& t = tris[best];
    const map::TriLM& f = frames[best];
    const float P[3] = {p[0], p[1], bestZ};
    const float w[3] = {P[0] - f.o[0], P[1] - f.o[1], P[2] - f.o[2]};
    float fs = ((w[0] * f.s[0] + w[1] * f.s[1] + w[2] * f.s[2]) - f.smin) / f.lux,
          ft = ((w[0] * f.t[0] + w[1] * f.t[1] + w[2] * f.t[2]) - f.tmin) / f.lux;
    fs = std::min(std::max(fs, 0.f), f.w - 1.001f);
    ft = std::min(std::max(ft, 0.f), f.h - 1.001f);
    const int lx = int(fs), ly = int(ft);
    const float fx = fs - lx, fy = ft - ly;
    const bool back =
        t.n[0] * (p[0] - t.p[0][0]) + t.n[1] * (p[1] - t.p[0][1]) + t.n[2] * (p[2] - t.p[0][2]) <
        0.f;
    const uint8_t* base = m.lmData() + (size_t(f.off) + (back ? size_t(f.w) * f.h : 0)) * 3;
    const uint16_t* lut = lightLut(lk);
    for (int k = 0; k < 3; ++k) {
        auto at = [&](int x, int y) { return lut[base[(size_t(y) * f.w + x) * 3 + k]] / 256.f; };
        rgb[k] = (at(lx, ly) * (1 - fx) + at(lx + 1, ly) * fx) * (1 - fy) +
                 (at(lx, ly + 1) * (1 - fx) + at(lx + 1, ly + 1) * fx) * fy;
    }
    return true;
}

void addDlight(Framebuffer& fb, const Camera& cam, const float pos[3], float radius,
               const float col[3]) {
    if (radius <= 0.f || fb.w <= 0 || fb.h <= 0) {
        return;
    }
    const float k = 0.01745329252f;
    const float cp = std::cos(cam.pitch * k), sp = std::sin(cam.pitch * k),
                cy = std::cos(cam.yaw * k), sy = std::sin(cam.yaw * k), cr = std::cos(cam.roll * k),
                sr = std::sin(cam.roll * k);
    const float f[3] = {cp * cy, cp * sy, -sp};
    const float r[3] = {-sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp};
    const float u[3] = {cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp};
    const float F = fb.w * 0.5f / std::tan(cam.fov * 0.5f * k);
    const float d[3] = {pos[0] - cam.eye[0], pos[1] - cam.eye[1], pos[2] - cam.eye[2]};
    const float lz = f[0] * d[0] + f[1] * d[1] + f[2] * d[2],
                lx = r[0] * d[0] + r[1] * d[1] + r[2] * d[2],
                ly = u[0] * d[0] + u[1] * d[1] + u[2] * d[2];
    const float inv = 1.f / radius;

    auto posAt = [&](int x, int y, float p[3]) {
        if (x < 0 || y < 0 || x >= fb.w || y >= fb.h) {
            return false;
        }
        const float iz = fb.invz[size_t(y) * fb.w + x];
        if (iz <= 0.f) {
            return false;
        }
        const float z = 1.f / iz;
        p[0] = ((x + .5f) - fb.w * 0.5f) / F * z;
        p[1] = (fb.h * 0.5f - (y + .5f)) / F * z;
        p[2] = z;
        return true;
    };
    auto tangent = [&](int x, int y, const float c[3], int sx, int sy, float t[3]) {
        for (int dir = 1; dir >= -1; dir -= 2) {
            float q[3];
            if (!posAt(x + sx * dir, y + sy * dir, q) ||
                std::fabs(q[2] - c[2]) > 0.08f * c[2] + 1.f) {
                continue;
            }
            for (int i = 0; i < 3; ++i) {
                t[i] = (q[i] - c[i]) * float(dir);
            }
            return true;
        }
        return false;
    };
    for (int y = 0; y < fb.h; ++y) {
        uint32_t* row = &fb.px[size_t(y) * fb.w];
        const float* zrow = &fb.invz[size_t(y) * fb.w];
        const float ny = (fb.h * 0.5f - (y + .5f)) / F;
        for (int x = 0; x < fb.w; ++x) {
            const float iz = zrow[x];
            if (iz <= 0.f) {
                continue;
            }
            const float z = 1.f / iz, nx = ((x + .5f) - fb.w * 0.5f) / F;
            const float dx = nx * z - lx, dy = ny * z - ly, dz = z - lz;
            const float dist2 = dx * dx + dy * dy + dz * dz;
            if (dist2 >= radius * radius) {
                continue;
            }
            const float dist = std::sqrt(dist2);
            float face = 1.f;
            const float c[3] = {nx * z, ny * z, z};
            float tx[3], ty[3];
            if (dist > 1e-3f && tangent(x, y, c, 1, 0, tx) && tangent(x, y, c, 0, 1, ty)) {
                float n[3] = {tx[1] * ty[2] - tx[2] * ty[1], tx[2] * ty[0] - tx[0] * ty[2],
                              tx[0] * ty[1] - tx[1] * ty[0]};
                const float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (nl > 1e-6f) {
                    float d = (n[0] * -c[0] + n[1] * -c[1] + n[2] * -c[2]) < 0.f ? -1.f : 1.f;
                    d /= nl;
                    face = std::max(0.f, d * (n[0] * -dx + n[1] * -dy + n[2] * -dz) / dist);
                }
            }
            const float g = (1.f - dist * inv) * (0.35f + 0.65f * face);
            const uint32_t p = row[x];
            int col3[3] = {int(p & 255), int((p >> 8) & 255), int((p >> 16) & 255)};
            for (int q = 0; q < 3; ++q) {
                col3[q] = std::min(
                    255, col3[q] + int(float(col3[q]) * col[q] * g * 1.5f + col[q] * g * 24.f));
            }
            row[x] = (p & 0xFF000000u) | uint32_t(col3[0]) | (uint32_t(col3[1]) << 8) |
                     (uint32_t(col3[2]) << 16);
        }
    }
}
} // namespace wr
