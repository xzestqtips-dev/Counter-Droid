#include "game/pm_world.h"
#include <cmath>
#include <algorithm>

void PmWorld::addBox(float x0, float y0, float z0, float x1, float y1, float z1) {
    boxes.push_back({{x0, y0, z0}, {x1, y1, z1}});
}

void PmWorld::buildTestLevel() {
    boxes.clear();
    addBox(-4096, -4096, -64, 4096, 4096, 0);
    addBox(300, -200, 0, 316, 200, 128);
    for (int i = 0; i < 6; ++i) {
        addBox(-200 - i * 24, -64, 0, -176 - i * 24, 64, 8.f * (i + 1));
    }
    addBox(100, -300, 0, 180, -240, 16);
    addBox(100, 240, 0, 180, 300, 24);
    addBox(-60, 400, 50, 60, 600, 64);
    ladderVols.clear();
    waterVols.clear();
    ladderVols.push_back(Box{{500, -16, 0}, {508, 16, 200}});
    waterVols.push_back(Box{{700, -100, 0}, {900, 100, 80}});
}

static const float kEps = 0.03125f;

namespace {

bool sweepOneBox(const Box& b, const float* s, const float* e, const float* d, const float* hmin,
                 const float* hmax, SweepResult& r, float& best, int& bestAxis, float& bestSign) {
    float mn[3], mx[3];
    for (int i = 0; i < 3; ++i) {
        mn[i] = b.mn[i] - hmax[i];
        mx[i] = b.mx[i] - hmin[i];
    }

    bool inside = true;
    for (int i = 0; i < 3; ++i) {
        if (!(s[i] > mn[i] + 0.001f && s[i] < mx[i] - 0.001f)) {
            inside = false;
            break;
        }
    }
    if (inside) {
        r.startsolid = true;
        bool endInside = true;
        for (int i = 0; i < 3; ++i) {
            if (!(e[i] > mn[i] + 0.001f && e[i] < mx[i] - 0.001f)) {
                endInside = false;
                break;
            }
        }
        if (endInside) {
            r.allsolid = true;
            r.fraction = 0;
            r.hit = true;
            for (int i = 0; i < 3; ++i) {
                r.endpos[i] = s[i];
            }
            return true;
        }
        return false;
    }

    float tin = -1e30f, tout = 1e30f;
    int ax = -1;
    float sg = 0;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-9f) {
            if (s[i] <= mn[i] || s[i] >= mx[i]) {
                return false;
            }
            continue;
        }
        float t1 = (mn[i] - s[i]) / d[i], t2 = (mx[i] - s[i]) / d[i];
        float near_ = d[i] > 0 ? t1 : t2, far_ = d[i] > 0 ? t2 : t1;
        if (near_ > tin) {
            tin = near_;
            ax = i;
            sg = d[i] > 0 ? -1.f : 1.f;
        }
        tout = std::min(tout, far_);
        if (tin >= tout) {
            return false;
        }
    }
    if (ax < 0 || tin < 0 || tin >= 1.f) {
        return false;
    }
    if (tin < best) {
        best = tin;
        bestAxis = ax;
        bestSign = sg;
    }
    return false;
}
} // namespace

SweepResult sweepBox(const PmWorld& w, const float* s, const float* e, const float* hmin,
                     const float* hmax) {
    SweepResult r;
    float d[3] = {e[0] - s[0], e[1] - s[1], e[2] - s[2]};
    float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float best = 1.f;
    int bestAxis = -1;
    float bestSign = 0;

    for (const Box& b : w.boxes) {
        if (sweepOneBox(b, s, e, d, hmin, hmax, r, best, bestAxis, bestSign)) {
            return r;
        }
    }

    if (bestAxis >= 0) {
        float f = best;
        if (len > 1e-6f) {
            f = std::max(0.f, f - kEps / len);
        }
        r.fraction = f;
        r.hit = true;
        r.normal[bestAxis] = bestSign;
    }
    for (int i = 0; i < 3; ++i) {
        r.endpos[i] = s[i] + d[i] * r.fraction;
    }
    return r;
}

bool pointSolid(const PmWorld& w, const float* p) {
    for (const Box& b : w.boxes) {
        if (p[0] > b.mn[0] && p[0] < b.mx[0] && p[1] > b.mn[1] && p[1] < b.mx[1] &&
            p[2] > b.mn[2] && p[2] < b.mx[2]) {
            return true;
        }
    }
    return false;
}

void TriCollider::add(const float* a, const float* b, const float* c, char surf, int src) {
    CollTri t;
    t.surf = surf;
    t.src = src;
    for (int i = 0; i < 3; ++i) {
        t.p[0][i] = a[i];
        t.p[1][i] = b[i];
        t.p[2][i] = c[i];
    }
    float e1[3], e2[3];
    for (int i = 0; i < 3; ++i) {
        e1[i] = b[i] - a[i];
        e2[i] = c[i] - a[i];
    }
    float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                  e1[0] * e2[1] - e1[1] * e2[0]};
    float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-6f) {
        return;
    }
    for (int i = 0; i < 3; ++i) {
        t.n[i] = n[i] / l;
    }
    tris.push_back(t);
}

void TriCollider::build() {
    if (tris.empty()) {
        return;
    }
    float mn[2] = {1e30f, 1e30f}, mx[2] = {-1e30f, -1e30f};
    for (const CollTri& t : tris) {
        for (int v = 0; v < 3; ++v) {
            for (int a = 0; a < 2; ++a) {
                mn[a] = std::min(mn[a], t.p[v][a]);
                mx[a] = std::max(mx[a], t.p[v][a]);
            }
        }
    }
    org[0] = mn[0] - 1;
    org[1] = mn[1] - 1;
    gw = int((mx[0] - org[0]) / cell) + 1;
    gh = int((mx[1] - org[1]) / cell) + 1;
    grid.assign(size_t(gw) * gh, {});
    for (int i = 0; i < int(tris.size()); ++i) {
        const CollTri& t = tris[size_t(i)];
        float a0 = std::min({t.p[0][0], t.p[1][0], t.p[2][0]}),
              a1 = std::max({t.p[0][0], t.p[1][0], t.p[2][0]});
        float b0 = std::min({t.p[0][1], t.p[1][1], t.p[2][1]}),
              b1 = std::max({t.p[0][1], t.p[1][1], t.p[2][1]});
        int x0 = int((a0 - org[0]) / cell), x1 = int((a1 - org[0]) / cell);
        int y0 = int((b0 - org[1]) / cell), y1 = int((b1 - org[1]) / cell);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                grid[size_t(y) * gw + x].push_back(i);
            }
        }
    }
    stamp.assign(tris.size(), 0);
    frame = 0;
}

template <class F> void TriCollider::query(float ax, float ay, float bx, float by, F&& fn) const {
    if (grid.empty()) {
        return;
    }
    if (++frame == 0) {
        std::fill(stamp.begin(), stamp.end(), 0u);
        frame = 1;
    }
    int x0 = std::max(0, int((ax - org[0]) / cell)),
        x1 = std::min(gw - 1, int((bx - org[0]) / cell));
    int y0 = std::max(0, int((ay - org[1]) / cell)),
        y1 = std::min(gh - 1, int((by - org[1]) / cell));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            for (int i : grid[size_t(y) * gw + x]) {
                if (stamp[size_t(i)] == frame) {
                    continue;
                }
                stamp[size_t(i)] = frame;
                fn(i);
            }
        }
    }
}

char TriCollider::surfaceBelow(float x, float y, float zTop, float zBottom) const {
    char best = 0;
    float bestZ = -1e30f;
    query(x - 1.f, y - 1.f, x + 1.f, y + 1.f, [&](int i) {
        const CollTri& t = tris[size_t(i)];
        if (std::fabs(t.n[2]) < 0.5f) {
            return;
        }
        float s[3];
        for (int k = 0; k < 3; ++k) {
            const float* a = t.p[k];
            const float* b = t.p[(k + 1) % 3];
            s[k] = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
        }
        const bool inside = (s[0] >= -0.01f && s[1] >= -0.01f && s[2] >= -0.01f) ||
                            (s[0] <= 0.01f && s[1] <= 0.01f && s[2] <= 0.01f);
        if (!inside) {
            return;
        }
        const float z = t.p[0][2] - (t.n[0] * (x - t.p[0][0]) + t.n[1] * (y - t.p[0][1])) / t.n[2];
        if (z > zTop + 1.f || z < zBottom || z <= bestZ) {
            return;
        }
        bestZ = z;
        best = t.surf;
    });
    return best;
}

char TriCollider::surfaceNear(const float* p, float tol) const {
    char best = 0;
    float bestD = tol;
    query(p[0] - tol, p[1] - tol, p[0] + tol, p[1] + tol, [&](int i) {
        const CollTri& t = tris[size_t(i)];
        const float d =
            t.n[0] * (p[0] - t.p[0][0]) + t.n[1] * (p[1] - t.p[0][1]) + t.n[2] * (p[2] - t.p[0][2]);
        if (std::fabs(d) >= bestD) {
            return;
        }
        const float q[3] = {p[0] - t.n[0] * d, p[1] - t.n[1] * d, p[2] - t.n[2] * d};
        float e0[3], e1[3], e2[3];
        for (int k = 0; k < 3; ++k) {
            e0[k] = t.p[1][k] - t.p[0][k];
            e1[k] = t.p[2][k] - t.p[0][k];
            e2[k] = q[k] - t.p[0][k];
        }
        const float d00 = e0[0] * e0[0] + e0[1] * e0[1] + e0[2] * e0[2],
                    d01 = e0[0] * e1[0] + e0[1] * e1[1] + e0[2] * e1[2],
                    d11 = e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2];
        const float d20 = e2[0] * e0[0] + e2[1] * e0[1] + e2[2] * e0[2],
                    d21 = e2[0] * e1[0] + e2[1] * e1[1] + e2[2] * e1[2];
        const float den = d00 * d11 - d01 * d01;
        if (std::fabs(den) < 1e-9f) {
            return;
        }
        const float v = (d11 * d20 - d01 * d21) / den, w = (d00 * d21 - d01 * d20) / den;
        if (v < -0.02f || w < -0.02f || v + w > 1.02f) {
            return;
        }
        bestD = std::fabs(d);
        best = t.surf;
    });
    return best;
}

namespace {

bool boxTri(const float* c, const float* h, const CollTri& t) {
    float v[3][3];
    for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < 3; ++i) {
            v[k][i] = t.p[k][i] - c[i];
        }
    }
    for (int i = 0; i < 3; ++i) {
        float mn = std::min({v[0][i], v[1][i], v[2][i]}),
              mx = std::max({v[0][i], v[1][i], v[2][i]});
        if (mn >= h[i] || mx <= -h[i]) {
            return false;
        }
    }
    {
        float d = t.n[0] * v[0][0] + t.n[1] * v[0][1] + t.n[2] * v[0][2];
        float r = h[0] * std::fabs(t.n[0]) + h[1] * std::fabs(t.n[1]) + h[2] * std::fabs(t.n[2]);
        if (std::fabs(d) >= r) {
            return false;
        }
    }
    float e[3][3];
    for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < 3; ++i) {
            e[k][i] = v[(k + 1) % 3][i] - v[k][i];
        }
    }
    for (int k = 0; k < 3; ++k) {
        for (int a = 0; a < 3; ++a) {
            float ax[3] = {0, 0, 0};
            if (a == 0) {
                ax[1] = -e[k][2];
                ax[2] = e[k][1];
            } else if (a == 1) {
                ax[0] = e[k][2];
                ax[2] = -e[k][0];
            } else {
                ax[0] = -e[k][1];
                ax[1] = e[k][0];
            }
            float p0 = ax[0] * v[0][0] + ax[1] * v[0][1] + ax[2] * v[0][2];
            float p1 = ax[0] * v[1][0] + ax[1] * v[1][1] + ax[2] * v[1][2];
            float p2 = ax[0] * v[2][0] + ax[1] * v[2][1] + ax[2] * v[2][2];
            float r = h[0] * std::fabs(ax[0]) + h[1] * std::fabs(ax[1]) + h[2] * std::fabs(ax[2]);
            if (r < 1e-9f) {
                continue;
            }
            if (std::min({p0, p1, p2}) >= r || std::max({p0, p1, p2}) <= -r) {
                return false;
            }
        }
    }
    return true;
}

float rayTri(const float* s, const float* d, const CollTri& t) {
    float e1[3], e2[3], pv[3], tv[3], qv[3];
    for (int i = 0; i < 3; ++i) {
        e1[i] = t.p[1][i] - t.p[0][i];
        e2[i] = t.p[2][i] - t.p[0][i];
    }
    pv[0] = d[1] * e2[2] - d[2] * e2[1];
    pv[1] = d[2] * e2[0] - d[0] * e2[2];
    pv[2] = d[0] * e2[1] - d[1] * e2[0];
    float det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
    if (std::fabs(det) < 1e-9f) {
        return -1;
    }
    float inv = 1.f / det;
    for (int i = 0; i < 3; ++i) {
        tv[i] = s[i] - t.p[0][i];
    }
    float u = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) * inv;
    if (u < 0 || u > 1) {
        return -1;
    }
    qv[0] = tv[1] * e1[2] - tv[2] * e1[1];
    qv[1] = tv[2] * e1[0] - tv[0] * e1[2];
    qv[2] = tv[0] * e1[1] - tv[1] * e1[0];
    float vv = (d[0] * qv[0] + d[1] * qv[1] + d[2] * qv[2]) * inv;
    if (vv < 0 || u + vv > 1) {
        return -1;
    }
    float tt = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) * inv;
    return tt >= 0 && tt <= 1 ? tt : -1;
}

SweepResult sweepMesh(const TriCollider& m, const float* s, const float* e, const float* hmin,
                      const float* hmax) {
    SweepResult r;
    float d[3] = {e[0] - s[0], e[1] - s[1], e[2] - s[2]};
    float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float h[3], off[3];
    for (int i = 0; i < 3; ++i) {
        h[i] = (hmax[i] - hmin[i]) * 0.5f;
        off[i] = (hmax[i] + hmin[i]) * 0.5f;
    }
    float qx0 = std::min(s[0], e[0]) + hmin[0] - 1, qx1 = std::max(s[0], e[0]) + hmax[0] + 1;
    float qy0 = std::min(s[1], e[1]) + hmin[1] - 1, qy1 = std::max(s[1], e[1]) + hmax[1] + 1;
    std::vector<int> cand;
    m.query(qx0, qy0, qx1, qy1, [&](int i) { cand.push_back(i); });
    for (int i = 0; i < 3; ++i) {
        r.endpos[i] = e[i];
    }
    if (cand.empty()) {
        return r;
    }

    if (h[0] < 1e-4f && h[1] < 1e-4f && h[2] < 1e-4f) {
        float best = 2;
        int bi = -1;
        for (int i : cand) {
            float t = rayTri(s, d, m.tris[size_t(i)]);
            if (t >= 0 && t < best) {
                best = t;
                bi = i;
            }
        }
        if (bi < 0) {
            return r;
        }
        const CollTri& t = m.tris[size_t(bi)];
        float sg = (t.n[0] * d[0] + t.n[1] * d[1] + t.n[2] * d[2]) > 0 ? -1.f : 1.f;
        r.hit = true;
        r.surf = t.surf;
        r.tri = t.src;
        r.fraction = len > 1e-6f ? std::max(0.f, best - kEps / len) : 0.f;
        for (int i = 0; i < 3; ++i) {
            r.normal[i] = t.n[i] * sg;
            r.endpos[i] = s[i] + d[i] * r.fraction;
        }
        return r;
    }

    auto overlapAt = [&](float f, int* which) {
        float c[3] = {s[0] + d[0] * f + off[0], s[1] + d[1] * f + off[1], s[2] + d[2] * f + off[2]};
        for (int i : cand) {
            if (boxTri(c, h, m.tris[size_t(i)])) {
                if (which) {
                    *which = i;
                }
                return true;
            }
        }
        return false;
    };
    if (overlapAt(0, nullptr)) {
        r.startsolid = true;
        if (len < 1e-6f || overlapAt(1, nullptr)) {
            r.allsolid = true;
            r.hit = true;
            r.fraction = 0;
            for (int i = 0; i < 3; ++i) {
                r.endpos[i] = s[i];
            }
        }
        return r;
    }
    if (len < 1e-6f) {
        return r;
    }
    const int steps = std::max(1, int(std::ceil(len / 4.f)));
    float lo = 0, hi = -1;
    for (int k = 1; k <= steps; ++k) {
        float f = float(k) / steps;
        if (overlapAt(f, nullptr)) {
            hi = f;
            break;
        }
        lo = f;
    }
    if (hi < 0) {
        return r;
    }
    for (int it = 0; it < 14; ++it) {
        float mid = (lo + hi) * 0.5f;
        if (overlapAt(mid, nullptr)) {
            hi = mid;
        } else {
            lo = mid;
        }
    }

    float c[3] = {s[0] + d[0] * hi + off[0], s[1] + d[1] * hi + off[1], s[2] + d[2] * hi + off[2]};
    float cs[3] = {s[0] + off[0], s[1] + off[1], s[2] + off[2]};
    float bestDot = 2;
    float nrm[3] = {0, 0, 1};
    for (int i : cand) {
        const CollTri& t = m.tris[size_t(i)];
        if (!boxTri(c, h, t)) {
            continue;
        }
        float side = t.n[0] * (cs[0] - t.p[0][0]) + t.n[1] * (cs[1] - t.p[0][1]) +
                     t.n[2] * (cs[2] - t.p[0][2]);
        float sg = side >= 0 ? 1.f : -1.f;
        float dn = (t.n[0] * d[0] + t.n[1] * d[1] + t.n[2] * d[2]) * sg / len;
        if (dn < bestDot) {
            bestDot = dn;
            for (int a = 0; a < 3; ++a) {
                nrm[a] = t.n[a] * sg;
            }
        }
    }
    r.hit = true;
    r.fraction = std::max(0.f, lo - kEps / len);
    for (int i = 0; i < 3; ++i) {
        r.normal[i] = nrm[i];
        r.endpos[i] = s[i] + d[i] * r.fraction;
    }
    return r;
}

// Quake's SV_RecursiveHullCheck on a clipnode hull: a point trace through the box-grown hull.
struct HullTrace {
    const map::ClipHulls& h;
    int head;
    bool allsolid = true, startsolid = false;
    float fraction = 1.f, endpos[3] = {}, normal[3] = {};

    int contents(int node, const float* p) const {
        while (node >= 0) {
            const int32_t* n = &h.nodes[size_t(node) * 3];
            const float* pl = &h.planes[size_t(n[0]) * 4];
            node = pl[0] * p[0] + pl[1] * p[1] + pl[2] * p[2] - pl[3] >= 0.f ? n[1] : n[2];
        }
        return node;
    }

    bool check(int node, float p1f, float p2f, const float* p1, const float* p2) {
        if (node < 0) {
            if (node != -2) {
                allsolid = false;
            } else {
                startsolid = true;
            }
            return true;
        }
        const int32_t* n = &h.nodes[size_t(node) * 3];
        const float* pl = &h.planes[size_t(n[0]) * 4];
        const float t1 = pl[0] * p1[0] + pl[1] * p1[1] + pl[2] * p1[2] - pl[3],
                    t2 = pl[0] * p2[0] + pl[1] * p2[1] + pl[2] * p2[2] - pl[3];
        if (t1 >= 0.f && t2 >= 0.f) {
            return check(n[1], p1f, p2f, p1, p2);
        }
        if (t1 < 0.f && t2 < 0.f) {
            return check(n[2], p1f, p2f, p1, p2);
        }
        const int side = t1 < 0.f ? 1 : 0;
        float frac = side ? (t1 + kEps) / (t1 - t2) : (t1 - kEps) / (t1 - t2);
        frac = std::min(1.f, std::max(0.f, frac));
        float midf = p1f + (p2f - p1f) * frac, mid[3];
        for (int i = 0; i < 3; ++i) {
            mid[i] = p1[i] + (p2[i] - p1[i]) * frac;
        }
        if (!check(n[1 + side], p1f, midf, p1, mid)) {
            return false;
        }
        if (contents(n[2 - side], mid) != -2) {
            return check(n[2 - side], midf, p2f, mid, p2);
        }
        if (allsolid) {
            return false;
        }
        for (int i = 0; i < 3; ++i) {
            normal[i] = side ? -pl[i] : pl[i];
        }
        while (contents(head, mid) == -2) { // rounding left the point inside: back off
            frac -= 0.1f;
            if (frac < 0.f) {
                fraction = midf;
                for (int i = 0; i < 3; ++i) {
                    endpos[i] = mid[i];
                }
                return false;
            }
            midf = p1f + (p2f - p1f) * frac;
            for (int i = 0; i < 3; ++i) {
                mid[i] = p1[i] + (p2[i] - p1[i]) * frac;
            }
        }
        fraction = midf;
        for (int i = 0; i < 3; ++i) {
            endpos[i] = mid[i];
        }
        return false;
    }
};

// Standing (+-16, +-16, +-36) or ducking (+-16, +-16, +-18) player box -> hull index, else -1.
int playerHull(const float* hmin, const float* hmax) {
    auto eq = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    if (!eq(hmin[0], -16) || !eq(hmin[1], -16) || !eq(hmax[0], 16) || !eq(hmax[1], 16)) {
        return -1;
    }
    if (eq(hmin[2], -36) && eq(hmax[2], 36)) {
        return 0;
    }
    if (eq(hmin[2], -18) && eq(hmax[2], 18)) {
        return 1;
    }
    return -1;
}
} // namespace

SweepResult sweepWorld(const PmWorld& w, const float* s, const float* e, const float* hmin,
                       const float* hmax) {
    SweepResult a = sweepBox(w, s, e, hmin, hmax);
    if (w.mesh.empty() || a.allsolid) {
        return a;
    }
    SweepResult b = sweepMesh(w.mesh, s, e, hmin, hmax);
    if (b.allsolid) {
        return b;
    }
    SweepResult& best = (b.hit && (!a.hit || b.fraction < a.fraction)) ? b : a;
    best.startsolid = a.startsolid || b.startsolid;
    // The player hulls also hold the invisible clip brushes (bridge floors, railings), which the
    // triangle list cannot see. Only a real hit from open space counts; start-solid is left to the mesh.
    const int hull = w.clip.valid() ? playerHull(hmin, hmax) : -1;
    if (hull >= 0) {
        HullTrace t{w.clip, w.clip.head[hull]};
        t.check(t.head, 0.f, 1.f, s, e);
        if (!t.startsolid && t.fraction < 1.f && (!best.hit || t.fraction < best.fraction)) {
            best.hit = true;
            best.fraction = t.fraction;
            for (int i = 0; i < 3; ++i) {
                best.endpos[i] = t.endpos[i];
                best.normal[i] = t.normal[i];
            }
            best.surf = 0;
            best.tri = -1;
        }
    }
    return best;
}

SweepResult sweepMove(const PmWorld& w, const float* s, const float* e, const float* hmin,
                      const float* hmax, int selfId) {
    SweepResult a = sweepWorld(w, s, e, hmin, hmax);
    if (!w.actorsSolid || w.actors.empty() || a.allsolid) {
        return a;
    }
    SweepResult r;
    float d[3] = {e[0] - s[0], e[1] - s[1], e[2] - s[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float best = 1.f;
    int bestAxis = -1;
    float bestSign = 0;
    for (const ActorBox& ab : w.actors) {
        if (ab.id == selfId) {
            continue;
        }
        if (sweepOneBox(ab.box, s, e, d, hmin, hmax, r, best, bestAxis, bestSign)) {
            return r;
        }
    }
    if (bestAxis >= 0) {
        float f = best;
        if (len > 1e-6f) {
            f = std::max(0.f, f - kEps / len);
        }
        r.fraction = f;
        r.hit = true;
        r.normal[bestAxis] = bestSign;
    }
    for (int i = 0; i < 3; ++i) {
        r.endpos[i] = s[i] + d[i] * r.fraction;
    }
    if (!r.hit && !r.startsolid) {
        return a;
    }
    SweepResult& pick = (r.hit && (!a.hit || r.fraction < a.fraction)) ? r : a;
    pick.startsolid = a.startsolid || r.startsolid;
    return pick;
}
