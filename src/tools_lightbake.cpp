#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "map/map.h"

using map::Tri;

static bool readFile(const std::string &p, std::vector<uint8_t> &out) {
    FILE *f = std::fopen(p.c_str(), "rb");
    if (!f) {
        return false;
    }
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(size_t(n));
    bool ok = std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

constexpr float kEps = 2e-4f;

struct Bvh {
    struct Node {
        float mn[3], mx[3];
        int l = -1, r = -1, start = 0, count = 0;
    };

    std::vector<Node> nodes;
    std::vector<int> idx;
    const std::vector<Tri> *T = nullptr;
    std::vector<std::array<float, 3>> cen_;

    void build(const std::vector<Tri> &tris) {
        T = &tris;
        idx.clear();
        for (size_t i = 0; i < tris.size(); ++i) {
            if (tris[i].solid) {
                idx.push_back(int(i));
            }
        }
        nodes.clear();
        nodes.reserve(idx.size());
        rec(0, int(idx.size()));
    }

    int rec(int a, int b) {
        int id = int(nodes.size());
        nodes.emplace_back();
        Node n;
        for (int k = 0; k < 3; ++k) {
            n.mn[k] = 1e30f;
            n.mx[k] = -1e30f;
        }
        float cmn[3] = {1e30f, 1e30f, 1e30f}, cmx[3] = {-1e30f, -1e30f, -1e30f};
        for (int i = a; i < b; ++i) {
            const Tri &t = (*T)[size_t(idx[size_t(i)])];
            float c[3] = {};
            for (int v = 0; v < 3; ++v) {
                for (int k = 0; k < 3; ++k) {
                    n.mn[k] = std::min(n.mn[k], t.p[v][k]);
                    n.mx[k] = std::max(n.mx[k], t.p[v][k]);
                    c[k] += t.p[v][k] / 3;
                }
            }
            for (int k = 0; k < 3; ++k) {
                cmn[k] = std::min(cmn[k], c[k]);
                cmx[k] = std::max(cmx[k], c[k]);
            }
        }
        if (b - a <= 4) {
            n.start = a;
            n.count = b - a;
            nodes[size_t(id)] = n;
            return id;
        }
        int ax = 0;
        for (int k = 1; k < 3; ++k) {
            if (cmx[k] - cmn[k] > cmx[ax] - cmn[ax]) {
                ax = k;
            }
        }
        auto cen = [&](int i) {
            const Tri &t = (*T)[size_t(i)];
            return (t.p[0][ax] + t.p[1][ax] + t.p[2][ax]) / 3;
        };
        int m = (a + b) / 2;
        std::nth_element(idx.begin() + a, idx.begin() + m, idx.begin() + b, [&](int x, int y) {
            return cen(x) < cen(y);
        });
        int l = rec(a, m), r = rec(m, b);
        n.l = l;
        n.r = r;
        nodes[size_t(id)] = n;
        return id;
    }

    static bool hitTri(const Tri &t, const float *o, const float *d, float tmax) {
        float e1[3] = {t.p[1][0] - t.p[0][0], t.p[1][1] - t.p[0][1], t.p[1][2] - t.p[0][2]};
        float e2[3] = {t.p[2][0] - t.p[0][0], t.p[2][1] - t.p[0][1], t.p[2][2] - t.p[0][2]};
        float p[3] = {
            d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]};
        float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
        if (std::fabs(det) < 1e-9f) {
            return false;
        }
        float inv = 1.f / det, tv[3] = {o[0] - t.p[0][0], o[1] - t.p[0][1], o[2] - t.p[0][2]};
        float u = (tv[0] * p[0] + tv[1] * p[1] + tv[2] * p[2]) * inv;
        if (u < -kEps || u > 1 + kEps) {
            return false;
        }
        float q[3] = {tv[1] * e1[2] - tv[2] * e1[1],
                      tv[2] * e1[0] - tv[0] * e1[2],
                      tv[0] * e1[1] - tv[1] * e1[0]};
        float v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
        if (v < -kEps || u + v > 1 + kEps) {
            return false;
        }
        float tt = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) * inv;
        return tt > 0.05f && tt < tmax;
    }

    bool anyHit(const float *o, const float *d, float tmax) const {
        int stack[64], sp = 0;
        stack[sp++] = 0;
        const float id[3] = {1.f / (std::fabs(d[0]) > 1e-12f ? d[0] : 1e-12f),
                             1.f / (std::fabs(d[1]) > 1e-12f ? d[1] : 1e-12f),
                             1.f / (std::fabs(d[2]) > 1e-12f ? d[2] : 1e-12f)};
        while (sp) {
            const Node &n = nodes[size_t(stack[--sp])];
            float t0 = 0, t1 = tmax;
            for (int k = 0; k < 3; ++k) {
                float a = (n.mn[k] - o[k]) * id[k], b = (n.mx[k] - o[k]) * id[k];
                if (a > b) {
                    std::swap(a, b);
                }
                t0 = std::max(t0, a);
                t1 = std::min(t1, b);
            }
            if (t0 > t1) {
                continue;
            }
            if (n.count) {
                for (int i = 0; i < n.count; ++i) {
                    if (hitTri((*T)[size_t(idx[size_t(n.start + i)])], o, d, tmax)) {
                        return true;
                    }
                }
            } else {
                stack[sp++] = n.l;
                stack[sp++] = n.r;
            }
        }
        return false;
    }
};

static uint32_t hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

static float rnd(uint32_t &s) {
    s = hash(s + 0x9e3779b9u);
    return (s & 0xFFFFFF) / float(0x1000000);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        std::printf("usage: lightbake <maps dir/> <name> [sunI ambI]\n");
        return 2;
    }
    const float sunI = argc > 3 ? float(std::atof(argv[3])) : 1.0f,
                ambI = argc > 4 ? float(std::atof(argv[4])) : 1.0f;
    map::Map m;
    std::string err;
    if (!m.load(argv[1], argv[2], &err, readFile)) {
        std::printf("load failed: %s\n", err.c_str());
        return 1;
    }
    const auto &tris = m.tris();
    const auto &fr = m.lmFrames();
    uint32_t total = 0;
    for (auto &f : fr) {
        total += uint32_t(2 * f.w * f.h);
    }
    std::printf("%zu tris, %u luxels\n", tris.size(), total);
    Bvh bvh;
    bvh.build(tris);
    float L[3] = {0.407f, 0.291f, 0.866f};
    {
        float l = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
        for (float &c : L) {
            c /= l;
        }
    }
    const float sunCol[3] = {0.80f * sunI, 0.80f * sunI, 0.40f * sunI};
    const float ambCol[3] = {0.17f * ambI, 0.19f * ambI, 0.24f * ambI};
    const int kAO = 16, kSun = 3;
    std::vector<uint8_t> out(size_t(total) * 3);
    auto t0 = std::chrono::steady_clock::now();
    for (size_t ti = 0; ti < tris.size(); ++ti) {
        const Tri &t = tris[ti];
        const map::TriLM &f = fr[ti];
        float c0[3] = {t.n[0], t.n[1], t.n[2]};
        for (int side = 0; side < 2; ++side) {
            float nl[3] = {c0[0], c0[1], c0[2]};
            if (side) {
                for (float &x : nl) {
                    x = -x;
                }
            }
            const float lam = std::max(0.f, nl[0] * L[0] + nl[1] * L[1] + nl[2] * L[2]);

            float bt[3] = {f.s[0], f.s[1], f.s[2]}, bb[3] = {nl[1] * bt[2] - nl[2] * bt[1],
                                                             nl[2] * bt[0] - nl[0] * bt[2],
                                                             nl[0] * bt[1] - nl[1] * bt[0]};

            float vs[3], vt[3];
            for (int v = 0; v < 3; ++v) {
                float d[3] = {t.p[v][0] - f.o[0], t.p[v][1] - f.o[1], t.p[v][2] - f.o[2]};
                vs[v] = d[0] * f.s[0] + d[1] * f.s[1] + d[2] * f.s[2];
                vt[v] = d[0] * f.t[0] + d[1] * f.t[1] + d[2] * f.t[2];
            }
            const float den = (vt[1] - vt[2]) * (vs[0] - vs[2]) + (vs[2] - vs[1]) * (vt[0] - vt[2]);
            for (int j = 0; j < f.h; ++j) {
                for (int i = 0; i < f.w; ++i) {
                    float ps = f.smin + i * f.lux, pt = f.tmin + j * f.lux, P[3];
                    float l0 =
                        ((vt[1] - vt[2]) * (ps - vs[2]) + (vs[2] - vs[1]) * (pt - vt[2])) / den;
                    float l1 = ((vt[2] - vt[0]) * (ps - vs[2]) + (vs[0] - vs[2]) * (pt - vt[2])) /
                               den,
                          l2 = 1 - l0 - l1;
                    l0 = std::max(l0, 0.f);
                    l1 = std::max(l1, 0.f);
                    l2 = std::max(l2, 0.f);
                    float ls = l0 + l1 + l2;
                    l0 /= ls;
                    l1 /= ls;
                    l2 /= ls;
                    for (int k = 0; k < 3; ++k) {
                        P[k] = t.p[0][k] * l0 + t.p[1][k] * l1 + t.p[2][k] * l2;
                    }
                    float org[3] = {P[0] + nl[0] * 1.5f, P[1] + nl[1] * 1.5f, P[2] + nl[2] * 1.5f};
                    uint32_t sd = hash(uint32_t(ti) * 7919u + uint32_t(j * 131 + i) + 17u);
                    float sun = 0.f;
                    if (lam > 0.f) {
                        auto sunAt = [&](const float *q, int rays) {
                            const float o2[3] = {
                                q[0] + nl[0] * 1.5f, q[1] + nl[1] * 1.5f, q[2] + nl[2] * 1.5f};
                            int lit = 0;
                            for (int k = 0; k < rays; ++k) {
                                float d[3] = {L[0] + (rnd(sd) - .5f) * 0.09f,
                                              L[1] + (rnd(sd) - .5f) * 0.09f,
                                              L[2] + (rnd(sd) - .5f) * 0.09f};
                                if (!bvh.anyHit(o2, d, 1e5f)) {
                                    ++lit;
                                }
                            }
                            return float(lit) / rays;
                        };
                        const float centre = sunAt(P, kSun);
                        float sum = 0.f;
                        int n = 0;
                        for (int dj = -1; dj <= 1; ++dj) {
                            for (int di = -1; di <= 1; ++di) {
                                float qs = ps + di * 0.5f * f.lux, qt = pt + dj * 0.5f * f.lux,
                                      Q[3];
                                float m0 = ((vt[1] - vt[2]) * (qs - vs[2]) +
                                            (vs[2] - vs[1]) * (qt - vt[2])) /
                                           den;
                                float m1 = ((vt[2] - vt[0]) * (qs - vs[2]) +
                                            (vs[0] - vs[2]) * (qt - vt[2])) /
                                           den,
                                      m2 = 1 - m0 - m1;
                                m0 = std::max(m0, 0.f);
                                m1 = std::max(m1, 0.f);
                                m2 = std::max(m2, 0.f);
                                const float ms = m0 + m1 + m2;
                                m0 /= ms;
                                m1 /= ms;
                                m2 /= ms;
                                for (int k = 0; k < 3; ++k) {
                                    Q[k] = t.p[0][k] * m0 + t.p[1][k] * m1 + t.p[2][k] * m2;
                                }
                                sum += sunAt(Q, 2);
                                ++n;
                            }
                        }
                        sun = lam * std::min(centre, sum / n);
                    }
                    int open = 0;
                    float rot = rnd(sd) * 6.2831853f;
                    for (int k = 0; k < kAO; ++k) {
                        float u1 = (k + rnd(sd)) / kAO, ph = rot + k * 2.399963f, r = std::sqrt(u1),
                              h = std::sqrt(std::max(0.f, 1 - u1));
                        float d[3];
                        for (int a = 0; a < 3; ++a) {
                            d[a] = bt[a] * std::cos(ph) * r + bb[a] * std::sin(ph) * r + nl[a] * h;
                        }
                        if (!bvh.anyHit(org, d, 700.f)) {
                            ++open;
                        }
                    }
                    const float ao = float(open) / kAO;
                    uint8_t *o =
                        &out[(size_t(f.off) + size_t(side) * f.w * f.h + size_t(j) * f.w + i) * 3];
                    for (int ch = 0; ch < 3; ++ch) {
                        float lin = sunCol[ch] * sun + ambCol[ch] * (0.30f + 0.70f * ao * ao);
                        o[ch] = uint8_t(
                            std::min(255.f,
                                     std::max(0.f,
                                              255.f * std::pow(std::min(1.f, std::max(0.f, lin)),
                                                               1.f / 2.2f) +
                                                  0.5f)));
                    }
                }
            }
        }
        if (ti % 1000 == 0) {
            std::printf(
                "  %zu/%zu  %.0fs\n",
                ti,
                tris.size(),
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        }
    }
    std::string path = std::string(argv[1]) + argv[2] + ".lm";
    FILE *fo = std::fopen(path.c_str(), "wb");
    if (!fo) {
        std::printf("cannot write %s\n", path.c_str());
        return 1;
    }
    uint32_t hd[4];
    std::memcpy(hd, "CSLM", 4);
    hd[1] = 1;
    hd[2] = uint32_t(tris.size());
    hd[3] = total;
    std::fwrite(hd, 1, 16, fo);
    std::fwrite(out.data(), 1, out.size(), fo);
    std::fclose(fo);
    std::printf("wrote %s (%zu bytes)\n", path.c_str(), 16 + out.size());
    return 0;
}
