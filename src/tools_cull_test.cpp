#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "map/map.h"
#include "render/viewmodel_math.h"
#include "render/world_cull.h"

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

static void viewProj(const float eye[3],
                     float pitch,
                     float yaw,
                     float fovDeg,
                     float aspect,
                     float nearZ,
                     float farZ,
                     float out[16]) {
    float f[3], r[3], u[3];
    vm::angleVectors(pitch, yaw, 0.f, f, r, u);
    const float fx = 1.f / std::tan(fovDeg * 0.5f * 0.01745329252f), fy = fx * aspect;
    const float a = (farZ + nearZ) / (nearZ - farZ), b = 2.f * farZ * nearZ / (nearZ - farZ);
    const float *rows[3] = {r, u, f};
    const float sg[3] = {1, 1, -1};
    float V[3][4];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            V[i][j] = rows[i][j] * sg[i];
        }
        V[i][3] = -(V[i][0] * eye[0] + V[i][1] * eye[1] + V[i][2] * eye[2]);
    }
    float M[4][4];
    for (int j = 0; j < 4; ++j) {
        M[0][j] = fx * V[0][j];
        M[1][j] = fy * V[1][j];
        M[2][j] = a * V[2][j] + (j == 3 ? b : 0.f);
        M[3][j] = -V[2][j];
    }
    for (int c = 0; c < 4; ++c) {
        for (int rr = 0; rr < 4; ++rr) {
            out[c * 4 + rr] = M[rr][c];
        }
    }
}

struct CV {
    float x, y, w;
};

static void rasterTri(const CV *v,
                      int W,
                      int H,
                      uint32_t id,
                      std::vector<float> &zb,
                      std::vector<uint32_t> *ids,
                      const std::vector<float> *ref) {
    float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
    if (std::fabs(area) < 1e-9f) {
        return;
    }
    const int x0 = std::max(0, int(std::floor(std::min({v[0].x, v[1].x, v[2].x})))),
              x1 = std::min(W - 1, int(std::ceil(std::max({v[0].x, v[1].x, v[2].x}))));
    const int y0 = std::max(0, int(std::floor(std::min({v[0].y, v[1].y, v[2].y})))),
              y1 = std::min(H - 1, int(std::ceil(std::max({v[0].y, v[1].y, v[2].y}))));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            float l0 = ((v[1].x - px) * (v[2].y - py) - (v[1].y - py) * (v[2].x - px)) / area;
            float l1 = ((v[2].x - px) * (v[0].y - py) - (v[2].y - py) * (v[0].x - px)) / area;
            float l2 = 1.f - l0 - l1;
            if (l0 < 0 || l1 < 0 || l2 < 0) {
                continue;
            }
            const float iz = l0 / v[0].w + l1 / v[1].w + l2 / v[2].w;
            const size_t i = size_t(y) * W + x;
            if (!ref) {
                if (iz > zb[i]) {
                    zb[i] = iz;
                }
            } else if (iz >= (*ref)[i] * (1.f - 2e-5f)) {
                ids->push_back(id);
            }
        }
    }
}

static void drawTri(const map::Tri &t,
                    const float vp[16],
                    float nearZ,
                    int W,
                    int H,
                    uint32_t id,
                    std::vector<float> &zb,
                    std::vector<uint32_t> *ids,
                    const std::vector<float> *ref) {
    struct C {
        float x, y, z, w;
    } c[3], out[8];

    int n = 0;
    for (int k = 0; k < 3; ++k) {
        const float *p = t.p[k];
        c[k] = {vp[0] * p[0] + vp[4] * p[1] + vp[8] * p[2] + vp[12],
                vp[1] * p[0] + vp[5] * p[1] + vp[9] * p[2] + vp[13],
                0,
                vp[3] * p[0] + vp[7] * p[1] + vp[11] * p[2] + vp[15]};
    }
    for (int k = 0; k < 3; ++k) {
        const C &a = c[k];
        const C &b = c[(k + 1) % 3];
        const bool ain = a.w >= nearZ, bin = b.w >= nearZ;
        if (ain) {
            out[n++] = a;
        }
        if (ain != bin) {
            const float s = (nearZ - a.w) / (b.w - a.w);
            out[n++] = {a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s, 0, nearZ};
        }
    }
    if (n < 3) {
        return;
    }
    CV s[8];
    for (int i = 0; i < n; ++i) {
        s[i] = {(out[i].x / out[i].w * 0.5f + 0.5f) * W,
                (1.f - (out[i].y / out[i].w * 0.5f + 0.5f)) * H,
                out[i].w};
    }
    for (int i = 1; i + 1 < n; ++i) {
        const CV tri[3] = {s[0], s[i], s[i + 1]};
        rasterTri(tri, W, H, id, zb, ids, ref);
    }
}

int main(int argc, char **argv) {
    if (argc < 3) {
        std::printf("usage: cull_test <maps dir/> <name> [cameras] [w h]\n");
        return 2;
    }
    map::Map m;
    std::string err;
    if (!m.load(argv[1], argv[2], &err, readFile)) {
        std::printf("FAIL load: %s\n", err.c_str());
        return 1;
    }
    const int N = argc > 3 ? std::atoi(argv[3]) : 300, W = argc > 5 ? std::atoi(argv[4]) : 480,
              H = argc > 5 ? std::atoi(argv[5]) : 270;
    const auto &tris = m.tris();
    wc::WorldCull wcull;
    std::vector<uint32_t> order;
    auto t0 = std::chrono::steady_clock::now();
    wcull.build(tris, m.textures(), order);
    const double buildMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("map %s: %zu tris -> %d leaves (<= %d tris), build %.1f ms\n",
                argv[2],
                tris.size(),
                wcull.stats().leavesTotal,
                wc::kLeafTris,
                buildMs);

    {
        std::vector<char> seen(tris.size(), 0);
        for (uint32_t o : order) {
            if (o >= tris.size() || seen[o]) {
                std::printf("FAIL order is not a permutation\n");
                return 1;
            }
            seen[o] = 1;
        }
    }
    std::vector<uint32_t> posOf(tris.size());
    for (size_t p = 0; p < order.size(); ++p) {
        posOf[order[p]] = uint32_t(p);
    }
    float diag = 0;
    for (int a = 0; a < 3; ++a) {
        diag += (m.maxs()[a] - m.mins()[a]) * (m.maxs()[a] - m.mins()[a]);
    }
    const float farZ = std::max(4096.f, std::sqrt(diag) * 1.1f + 512.f);
    const float aspect = float(W) / float(H);
    srand(12345);
    auto rnd = [] { return float(rand()) / float(RAND_MAX); };
    long fails = 0, checked = 0;
    double sumLeaf = 0, sumLeafF = 0, sumTri = 0, sumMs = 0, sumOcc = 0;
    int cams = 0;
    for (int ci = 0; ci < N; ++ci) {
        float eye[3];
        if (ci < int(m.spawns().size())) {
            const auto &s = m.spawns()[size_t(ci)];
            eye[0] = s.origin[0];
            eye[1] = s.origin[1];
            eye[2] = s.origin[2] + 64.f;
        } else {
            const map::Tri *t = nullptr;
            for (int k = 0; k < 200 && !t; ++k) {
                const map::Tri &c = tris[size_t(rand()) % tris.size()];
                if (c.n[2] > 0.8f) {
                    t = &c;
                }
            }
            if (!t) {
                continue;
            }
            for (int a = 0; a < 3; ++a) {
                eye[a] = (t->p[0][a] + t->p[1][a] + t->p[2][a]) / 3.f;
            }
            eye[2] += 64.f;
        }
        const float pitch = (rnd() - 0.5f) * 90.f, yaw = rnd() * 360.f, fov = 70.f + rnd() * 50.f;
        float vp[16];
        viewProj(eye, pitch, yaw, fov, aspect, 2.f, farZ, vp);
        wc::WorldCull::Options o;
        o.nearZ = 2.f;
        o.occW = 128;
        o.occH = int(128.f / aspect + 0.5f);
        auto a0 = std::chrono::steady_clock::now();
        wcull.cull(vp, eye, o);
        sumMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a0)
                     .count();
        std::vector<char> kept(tris.size(), 0);
        for (int t = 0; t < wcull.numTextures(); ++t) {
            for (const wc::Run *r = wcull.runsBegin(t); r != wcull.runsEnd(t); ++r) {
                for (uint32_t k = 0; k < r->count; ++k) {
                    kept[r->first + k] = 1;
                }
            }
        }

        std::vector<float> zb(size_t(W) * H, 0.f);
        std::vector<uint32_t> ids;
        for (size_t i = 0; i < tris.size(); ++i) {
            drawTri(tris[i], vp, 2.f, W, H, uint32_t(i), zb, nullptr, nullptr);
        }
        for (size_t i = 0; i < tris.size(); ++i) {
            drawTri(tris[i], vp, 2.f, W, H, uint32_t(i), zb, &ids, &zb);
        }
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        int bad = 0;
        for (uint32_t id : ids) {
            ++checked;
            if (!kept[posOf[id]]) {
                if (++bad <= 3 && fails < 12) {
                    std::printf(
                        "  cam %d (%.0f %.0f %.0f p%.0f y%.0f): visible tri %u was culled\n",
                        ci,
                        eye[0],
                        eye[1],
                        eye[2],
                        pitch,
                        yaw,
                        id);
                }
            }
        }
        fails += bad;
        sumLeaf += wcull.stats().leavesVisible;
        sumLeafF += wcull.stats().leavesFrustum;
        sumTri += wcull.stats().trisVisible;
        sumOcc += wcull.stats().occluderTris;
        ++cams;
    }
    std::printf("%d cameras: frustum keeps %.1f%% of leaves, frustum+occlusion keeps %.1f%% of "
                "leaves / %.1f%% of triangles (avg %.0f tris, %.0f occluder tris)\n",
                cams,
                100.0 * sumLeafF / cams / wcull.stats().leavesTotal,
                100.0 * sumLeaf / cams / wcull.stats().leavesTotal,
                100.0 * sumTri / cams / double(tris.size()),
                sumTri / cams,
                sumOcc / cams);
    std::printf("cull() %.3f ms per frame on average\n", sumMs / cams);
    std::printf("%s: %ld visible triangles checked, %ld wrongly culled\n",
                fails ? "FAIL" : "PASS",
                checked,
                fails);
    return fails ? 1 : 0;
}
