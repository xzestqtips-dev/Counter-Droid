#include "game/nav.h"
#include <algorithm>
#include <cstring>
#include <chrono>
#include <cmath>
#include <queue>

namespace nav {
namespace {
const float kMn[3] = {-20, -20, -36}, kMx[3] = {20, 20, 36};
constexpr float kStep = 16.f, kJumpUp = 38.f, kMaxDrop = 150.f;

bool clear(const PmWorld &w, const float *a, const float *b) {
    const SweepResult r = sweepWorld(w, a, b, kMn, kMx);
    return !r.startsolid && r.fraction >= 0.999f;
}

bool canGo(const PmWorld &w, const float *A, const float *B, uint8_t &flags) {
    const float dz = B[2] - A[2];
    if (dz > kJumpUp || dz < -kMaxDrop) {
        return false;
    }
    flags = 0;
    float s[3] = {A[0], A[1], A[2]};
    if (dz > 0.5f) {
        const float lift = dz <= kStep ? dz : dz + 1.f;
        if (dz > kStep) {
            flags |= kJump;
        }
        const float u[3] = {A[0], A[1], A[2] + lift};
        if (!clear(w, s, u)) {
            return false;
        }
        s[2] = u[2];
    }
    const float e[3] = {B[0], B[1], s[2]};
    if (!clear(w, s, e)) {
        return false;
    }
    if (s[2] - B[2] > 0.5f) {
        const float d[3] = {B[0], B[1], B[2] - 2.f};
        const SweepResult r = sweepWorld(w, e, d, kMn, kMx);
        if (r.startsolid || !r.hit || std::fabs(r.endpos[2] - B[2]) > 1.5f || r.normal[2] < 0.7f) {
            return false;
        }
        if (s[2] - B[2] > 20.f) {
            flags |= kDrop;
        }
    }
    return true;
}
} // namespace

void Graph::build(const PmWorld &w,
                  const float mins[3],
                  const float maxs[3],
                  const std::vector<std::array<float, 3>> &seeds,
                  float cell) {
    const auto t0 = std::chrono::steady_clock::now();
    nodes_.clear();
    adj_.clear();
    colStart_.clear();
    spots_.clear();
    cell_ = cell;
    ox_ = mins[0];
    oy_ = mins[1];
    nx_ = int(std::ceil((maxs[0] - mins[0]) / cell));
    ny_ = int(std::ceil((maxs[1] - mins[1]) / cell));
    std::vector<Node> n;
    colStart_.assign(size_t(nx_) * ny_ + 1, 0);
    for (int iy = 0; iy < ny_; ++iy) {
        for (int ix = 0; ix < nx_; ++ix) {
            colStart_[size_t(col(ix, iy))] = int(n.size());
            const float x = ox_ + (ix + 0.5f) * cell, y = oy_ + (iy + 0.5f) * cell;
            float z = maxs[2] + 36.f;
            for (int guard = 0; guard < 40 && z > mins[2] - 40.f; ++guard) {
                const float a[3] = {x, y, z}, b[3] = {x, y, mins[2] - 80.f};
                const SweepResult r = sweepWorld(w, a, b, kMn, kMx);
                if (r.startsolid) {
                    z -= 16.f;
                    continue;
                }
                if (!r.hit) {
                    break;
                }
                if (r.normal[2] >= 0.7f) {
                    n.push_back({{x, y, r.endpos[2] + 0.1f}});
                }
                z = r.endpos[2] - 74.f;
            }
        }
    }
    colStart_[size_t(nx_) * ny_] = int(n.size());
    std::vector<std::vector<Edge>> adj(n.size());
    for (int iy = 0; iy < ny_; ++iy) {
        for (int ix = 0; ix < nx_; ++ix) {
            for (int i = colStart_[size_t(col(ix, iy))]; i < colStart_[size_t(col(ix, iy)) + 1];
                 ++i) {
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!dx && !dy) {
                            continue;
                        }
                        const int jx = ix + dx, jy = iy + dy;
                        if (jx < 0 || jy < 0 || jx >= nx_ || jy >= ny_) {
                            continue;
                        }
                        for (int j = colStart_[size_t(col(jx, jy))];
                             j < colStart_[size_t(col(jx, jy)) + 1];
                             ++j) {
                            uint8_t fl;
                            if (!canGo(w, n[size_t(i)].p, n[size_t(j)].p, fl)) {
                                continue;
                            }
                            const float ddx = n[size_t(j)].p[0] - n[size_t(i)].p[0],
                                        ddy = n[size_t(j)].p[1] - n[size_t(i)].p[1],
                                        ddz = n[size_t(j)].p[2] - n[size_t(i)].p[2];
                            adj[size_t(i)].push_back({j,
                                                      std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz) +
                                                          ((fl & kJump) ? 24.f : 0.f) +
                                                          ((fl & kDrop) ? 12.f : 0.f),
                                                      fl});
                        }
                    }
                }
            }
        }
    }

    const int N = int(n.size());
    std::vector<std::vector<int>> radj;
    radj.resize(size_t(N));
    for (int i = 0; i < N; ++i) {
        for (const Edge &e : adj[size_t(i)]) {
            radj[size_t(e.to)].push_back(i);
        }
    }
    auto nearestRaw = [&](const float *p) {
        const int ix = std::clamp(int((p[0] - ox_) / cell_), 0, nx_ - 1),
                  iy = std::clamp(int((p[1] - oy_) / cell_), 0, ny_ - 1);
        int best = -1;
        float bd = 1e30f;
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int jx = ix + dx, jy = iy + dy;
                if (jx < 0 || jy < 0 || jx >= nx_ || jy >= ny_) {
                    continue;
                }
                for (int j = colStart_[size_t(col(jx, jy))]; j < colStart_[size_t(col(jx, jy)) + 1];
                     ++j) {
                    const float *q = n[size_t(j)].p;
                    const float d = (q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) +
                                    4.f * (q[2] - p[2]) * (q[2] - p[2]);
                    if (d < bd) {
                        bd = d;
                        best = j;
                    }
                }
            }
        }
        return best;
    };
    std::vector<int> start;
    for (const auto &s : seeds) {
        const float a[3] = {s[0], s[1], s[2] + 36.f}, b[3] = {s[0], s[1], s[2] - 4096.f};
        const SweepResult r = sweepWorld(w, a, b, kMn, kMx);
        if (r.startsolid || !r.hit) {
            continue;
        }
        const float p[3] = {s[0], s[1], r.endpos[2]};
        const int k = nearestRaw(p);
        if (k >= 0) {
            start.push_back(k);
        }
    }
    std::vector<char> fwd(size_t(N), 0), bwd(size_t(N), 0);
    auto flood = [&](std::vector<char> &mark, auto &&next) {
        std::vector<int> st = start;
        for (int s : st) {
            mark[size_t(s)] = 1;
        }
        while (!st.empty()) {
            const int c = st.back();
            st.pop_back();
            next(c, [&](int t) {
                if (!mark[size_t(t)]) {
                    mark[size_t(t)] = 1;
                    st.push_back(t);
                }
            });
        }
    };
    flood(fwd, [&](int c, auto &&add) {
        for (const Edge &e : adj[size_t(c)]) {
            add(e.to);
        }
    });
    flood(bwd, [&](int c, auto &&add) {
        for (int t : radj[size_t(c)]) {
            add(t);
        }
    });
    std::vector<int> remap(size_t(N), -1);
    int kept = 0;
    for (int i = 0; i < N; ++i) {
        if (fwd[size_t(i)] && bwd[size_t(i)]) {
            remap[size_t(i)] = kept++;
        }
    }
    nodes_.resize(size_t(kept));
    adj_.assign(size_t(kept), {});
    std::vector<int> newStart(colStart_.size(), 0);
    for (int i = 0; i < N; ++i) {
        if (remap[size_t(i)] < 0) {
            continue;
        }
        nodes_[size_t(remap[size_t(i)])] = n[size_t(i)];
        for (const Edge &e : adj[size_t(i)]) {
            if (remap[size_t(e.to)] >= 0) {
                adj_[size_t(remap[size_t(i)])].push_back({remap[size_t(e.to)], e.cost, e.flags});
            }
        }
    }
    for (size_t c = 0; c < colStart_.size(); ++c) {
        int k = colStart_[c];
        while (k < N && remap[size_t(k)] < 0) {
            ++k;
        }
        newStart[c] = k < N ? remap[size_t(k)] : kept;
    }
    colStart_ = newStart;
    buildMs_ =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

namespace {
constexpr uint32_t kCacheMagic = 0x3156414Eu;
}

std::vector<uint8_t> Graph::serialize() const {
    std::vector<uint8_t> o;
    auto put = [&](const void *p, size_t n) {
        const uint8_t *b = static_cast<const uint8_t *>(p);
        o.insert(o.end(), b, b + n);
    };
    auto i32 = [&](int32_t v) { put(&v, 4); };
    auto f32 = [&](float v) { put(&v, 4); };
    const uint32_t magic = kCacheMagic;
    put(&magic, 4);
    i32(nx_);
    i32(ny_);
    f32(cell_);
    f32(ox_);
    f32(oy_);
    i32(int32_t(nodes_.size()));
    i32(int32_t(colStart_.size()));
    for (const Node &n : nodes_) {
        for (int k = 0; k < 3; ++k) {
            f32(n.p[k]);
        }
    }
    for (int c : colStart_) {
        i32(c);
    }
    for (const auto &a : adj_) {
        i32(int32_t(a.size()));
        for (const Edge &e : a) {
            i32(e.to);
            f32(e.cost);
            o.push_back(e.flags);
        }
    }
    return o;
}

bool Graph::deserialize(const std::vector<uint8_t> &d) {
    size_t p = 0;
    bool ok = true;
    auto get = [&](void *dst, size_t n) {
        if (!ok || n > d.size() - p) {
            ok = false;
            return;
        }
        std::memcpy(dst, d.data() + p, n);
        p += n;
    };
    auto i32 = [&]() {
        int32_t v = 0;
        get(&v, 4);
        return v;
    };
    auto f32 = [&]() {
        float v = 0;
        get(&v, 4);
        return v;
    };
    uint32_t magic = 0;
    get(&magic, 4);
    if (!ok || magic != kCacheMagic) {
        return false;
    }
    Graph g;
    g.nx_ = i32();
    g.ny_ = i32();
    g.cell_ = f32();
    g.ox_ = f32();
    g.oy_ = f32();
    const int32_t nn = i32(), nc = i32();
    if (!ok || g.nx_ <= 0 || g.ny_ <= 0 || nn <= 0 || nn > 4000000 ||
        int64_t(nc) != int64_t(g.nx_) * g.ny_ + 1 || size_t(nn) * 12 + size_t(nc) * 4 > d.size()) {
        return false;
    }
    g.nodes_.resize(size_t(nn));
    g.colStart_.resize(size_t(nc));
    g.adj_.assign(size_t(nn), {});
    for (Node &n : g.nodes_) {
        for (int k = 0; k < 3; ++k) {
            n.p[k] = f32();
        }
    }
    for (int &c : g.colStart_) {
        c = i32();
        if (c < 0 || c > nn) {
            ok = false;
        }
    }
    for (auto &a : g.adj_) {
        const int32_t ne = i32();
        if (!ok || ne < 0 || size_t(ne) * 9 > d.size() - p) {
            return false;
        }
        a.resize(size_t(ne));
        for (Edge &e : a) {
            e.to = i32();
            e.cost = f32();
            uint8_t fl = 0;
            get(&fl, 1);
            e.flags = fl;
            if (e.to < 0 || e.to >= nn) {
                ok = false;
            }
        }
    }
    if (!ok) {
        return false;
    }
    *this = std::move(g);
    return true;
}

bool Graph::applyMesh(const std::vector<uint8_t> &d, float sc, const float off[3]) {
    size_t p = 0;
    bool ok = true;
    auto need = [&](size_t n) {
        if (!ok || n > d.size() - p) {
            ok = false;
        }
        return ok;
    };
    auto u = [&](int n) {
        uint32_t v = 0;
        if (need(size_t(n))) {
            for (int i = 0; i < n; ++i) {
                v |= uint32_t(d[p + size_t(i)]) << (8 * i);
            }
            p += size_t(n);
        }
        return v;
    };
    auto f = [&] {
        const uint32_t v = u(4);
        float x;
        std::memcpy(&x, &v, 4);
        return x;
    };
    auto skip = [&](size_t n) {
        if (need(n)) {
            p += n;
        }
    };
    if (u(4) != 0xFEEDFACEu || u(4) != 5u) {
        return false;
    }
    u(4);
    for (uint32_t n = u(2); ok && n; --n) {
        skip(u(2));
    }

    struct Area {
        float lo[3], hi[3];
    };

    std::vector<Area> areas;
    std::vector<std::array<float, 3>> hides;
    std::vector<uint8_t> hideFlags;
    for (uint32_t na = u(4); ok && na; --na) {
        u(4);
        u(1);
        Area a;
        for (int k = 0; k < 3; ++k) {
            a.lo[k] = f() * sc + off[k];
        }
        for (int k = 0; k < 3; ++k) {
            a.hi[k] = f() * sc + off[k];
        }
        const float ne = f() * sc + off[2], sw = f() * sc + off[2];
        for (int dir = 0; dir < 4; ++dir) {
            skip(size_t(u(4)) * 4);
        }
        for (uint32_t n = u(1); ok && n; --n) {
            u(4);
            std::array<float, 3> h;
            for (int k = 0; k < 3; ++k) {
                h[size_t(k)] = f() * sc + off[k];
            }
            hideFlags.push_back(uint8_t(u(1)));
            hides.push_back(h);
        }
        skip(size_t(u(1)) * 14);
        for (uint32_t n = u(4); ok && n; --n) {
            skip(10);
            skip(size_t(u(1)) * 5);
        }
        u(2);
        const float zs[4] = {a.lo[2], a.hi[2], ne, sw};
        a.lo[2] = *std::min_element(zs, zs + 4);
        a.hi[2] = *std::max_element(zs, zs + 4);
        areas.push_back(a);
    }
    if (!ok || areas.empty() || nodes_.empty()) {
        return false;
    }
    std::vector<char> in(nodes_.size(), 0);
    for (size_t i = 0; i < nodes_.size(); ++i) {
        const float *q = nodes_[i].p;
        const float z = q[2] - 36.f;
        for (const Area &a : areas) {
            if (q[0] >= a.lo[0] - 8 && q[0] <= a.hi[0] + 8 && q[1] >= a.lo[1] - 8 &&
                q[1] <= a.hi[1] + 8 && z >= a.lo[2] - 24 && z <= a.hi[2] + 24) {
                in[i] = 1;
                break;
            }
        }
    }
    for (auto &es : adj_) {
        for (Edge &e : es) {
            if (!in[size_t(e.to)]) {
                e.cost *= 2.f;
            }
        }
    }
    spots_.clear();
    spotFlags_.clear();
    for (size_t i = 0; i < hides.size(); ++i) {
        const auto &h = hides[i];
        const float at[3] = {h[0], h[1], h[2] + 36.f};
        const int n = nearest(at, 48.f);
        if (n >= 0) {
            spots_.push_back(n);
            spotFlags_.push_back(hideFlags[i]);
        }
    }
    return true;
}

int Graph::edgeCount() const {
    int c = 0;
    for (const auto &a : adj_) {
        c += int(a.size());
    }
    return c;
}

int Graph::nearest(const float p[3], float maxDist) const {
    if (nodes_.empty()) {
        return -1;
    }
    const int ix = std::clamp(int((p[0] - ox_) / cell_), 0, nx_ - 1),
              iy = std::clamp(int((p[1] - oy_) / cell_), 0, ny_ - 1);
    const int r = int(std::ceil(maxDist / cell_));
    int best = -1;
    float bd = maxDist * maxDist;
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            const int jx = ix + dx, jy = iy + dy;
            if (jx < 0 || jy < 0 || jx >= nx_ || jy >= ny_) {
                continue;
            }
            for (int j = colStart_[size_t(col(jx, jy))]; j < colStart_[size_t(col(jx, jy)) + 1];
                 ++j) {
                const float *q = nodes_[size_t(j)].p;
                if (std::fabs(q[2] - p[2]) > 60.f) {
                    continue;
                }
                const float d = (q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) +
                                (q[2] - p[2]) * (q[2] - p[2]);
                if (d < bd) {
                    bd = d;
                    best = j;
                }
            }
        }
    }
    return best;
}

void Graph::nearby(const float p[3], float r, float dz, std::vector<int> &out) const {
    out.clear();
    if (nodes_.empty()) {
        return;
    }
    const int ix = std::clamp(int((p[0] - ox_) / cell_), 0, nx_ - 1),
              iy = std::clamp(int((p[1] - oy_) / cell_), 0, ny_ - 1);
    const int rc = int(std::ceil(r / cell_));
    for (int dy = -rc; dy <= rc; ++dy) {
        for (int dx = -rc; dx <= rc; ++dx) {
            const int jx = ix + dx, jy = iy + dy;
            if (jx < 0 || jy < 0 || jx >= nx_ || jy >= ny_) {
                continue;
            }
            for (int j = colStart_[size_t(col(jx, jy))]; j < colStart_[size_t(col(jx, jy)) + 1];
                 ++j) {
                const float *q = nodes_[size_t(j)].p;
                if (std::fabs(q[2] - p[2]) > dz) {
                    continue;
                }
                if ((q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) <= r * r) {
                    out.push_back(j);
                }
            }
        }
    }
}

uint8_t Graph::edgeFlags(int a, int b) const {
    for (const Edge &e : adj_[size_t(a)]) {
        if (e.to == b) {
            return e.flags;
        }
    }
    return 0;
}

bool Graph::findPath(int from, int to, std::vector<int> &out) const {
    out.clear();
    const int N = count();
    if (from < 0 || to < 0 || from >= N || to >= N) {
        return false;
    }
    if (from == to) {
        out.push_back(from);
        return true;
    }
    std::vector<float> g(size_t(N), 1e30f);
    std::vector<int> prev(size_t(N), -1);
    std::vector<char> done(size_t(N), 0);
    auto h = [&](int i) {
        const float *a = nodes_[size_t(i)].p;
        const float *b = nodes_[size_t(to)].p;
        return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                         (a[2] - b[2]) * (a[2] - b[2]));
    };
    using QE = std::pair<float, int>;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
    g[size_t(from)] = 0;
    q.push({h(from), from});
    while (!q.empty()) {
        const int c = q.top().second;
        q.pop();
        if (done[size_t(c)]) {
            continue;
        }
        done[size_t(c)] = 1;
        if (c == to) {
            break;
        }
        for (const Edge &e : adj_[size_t(c)]) {
            const float ng = g[size_t(c)] + e.cost;
            if (ng < g[size_t(e.to)]) {
                g[size_t(e.to)] = ng;
                prev[size_t(e.to)] = c;
                q.push({ng + h(e.to), e.to});
            }
        }
    }
    if (prev[size_t(to)] < 0) {
        return false;
    }
    for (int c = to; c >= 0; c = prev[size_t(c)]) {
        out.push_back(c);
    }
    std::reverse(out.begin(), out.end());
    return true;
}
} // namespace nav
