#include "render/world_cull.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace wc {

void Frustum::fromViewProj(const float m[16]) {
    auto row = [&](int r, float o[4]) {
        for (int c = 0; c < 4; ++c) {
            o[c] = m[c * 4 + r];
        }
    };
    float r0[4], r1[4], r2[4], r3[4];
    row(0, r0);
    row(1, r1);
    row(2, r2);
    row(3, r3);
    for (int i = 0; i < 4; ++i) {
        pl[0][i] = r3[i] + r0[i];
        pl[1][i] = r3[i] - r0[i];
        pl[2][i] = r3[i] + r1[i];
        pl[3][i] = r3[i] - r1[i];
        pl[4][i] = r3[i] + r2[i];
        pl[5][i] = r3[i] - r2[i];
    }
}

int Frustum::classify(const float mn[3], const float mx[3]) const {
    int res = 2;
    for (int i = 0; i < 6; ++i) {
        const float *p = pl[i];
        const float px = p[0] >= 0 ? mx[0] : mn[0], py = p[1] >= 0 ? mx[1] : mn[1],
                    pz = p[2] >= 0 ? mx[2] : mn[2];
        if (p[0] * px + p[1] * py + p[2] * pz + p[3] < 0.f) {
            return 0;
        }
        const float nx = p[0] >= 0 ? mn[0] : mx[0], ny = p[1] >= 0 ? mn[1] : mx[1],
                    nz = p[2] >= 0 ? mn[2] : mx[2];
        if (p[0] * nx + p[1] * ny + p[2] * nz + p[3] < 0.f) {
            res = 1;
        }
    }
    return res;
}

int WorldCull::buildNode(std::vector<uint32_t> &idx,
                         size_t b,
                         size_t e,
                         const std::vector<std::array<float, 3>> &cen) {
    const int ni = int(nodes_.size());
    nodes_.emplace_back();
    Node n;
    n.leafBegin = int(leaves_.size());
    for (int a = 0; a < 3; ++a) {
        n.mn[a] = 1e30f;
        n.mx[a] = -1e30f;
    }
    float cmn[3] = {1e30f, 1e30f, 1e30f}, cmx[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t i = b; i < e; ++i) {
        const map::Tri &t = (*tris_)[idx[i]];
        for (int k = 0; k < 3; ++k) {
            for (int a = 0; a < 3; ++a) {
                n.mn[a] = std::min(n.mn[a], t.p[k][a]);
                n.mx[a] = std::max(n.mx[a], t.p[k][a]);
            }
        }
        for (int a = 0; a < 3; ++a) {
            cmn[a] = std::min(cmn[a], cen[idx[i]][a]);
            cmx[a] = std::max(cmx[a], cen[idx[i]][a]);
        }
    }
    for (int a = 0; a < 3; ++a) {
        n.mn[a] -= 0.01f;
        n.mx[a] += 0.01f;
    }
    if (e - b <= size_t(kLeafTris)) {
        Leaf lf;
        lf.triBegin = uint32_t(leafTris_.size());
        lf.triCount = uint32_t(e - b);
        std::vector<uint32_t> g(idx.begin() + long(b), idx.begin() + long(e));
        auto texOf = [&](uint32_t i) {
            const int t = (*tris_)[i].tex;
            return (t >= 0 && t < numTex_) ? t : 0;
        };
        std::stable_sort(
            g.begin(), g.end(), [&](uint32_t x, uint32_t y) { return texOf(x) < texOf(y); });
        lf.runBegin = uint32_t(leafRuns_.size());
        for (size_t i = 0; i < g.size(); ++i) {
            if (i == 0 || texOf(g[i]) != texOf(g[i - 1])) {
                leafRuns_.push_back({texOf(g[i]), 0, 0});
            }
            ++leafRuns_.back().count;
        }
        lf.runEnd = uint32_t(leafRuns_.size());
        leafTris_.insert(leafTris_.end(), g.begin(), g.end());
        leaves_.push_back(lf);
        n.leafEnd = int(leaves_.size());
        nodes_[size_t(ni)] = n;
        return ni;
    }
    int axis = 0;
    float ext = cmx[0] - cmn[0];
    for (int a = 1; a < 3; ++a) {
        if (cmx[a] - cmn[a] > ext) {
            ext = cmx[a] - cmn[a];
            axis = a;
        }
    }
    const size_t mid = b + (e - b) / 2;
    std::nth_element(
        idx.begin() + long(b),
        idx.begin() + long(mid),
        idx.begin() + long(e),
        [&](uint32_t x, uint32_t y) { return cen[x][size_t(axis)] < cen[y][size_t(axis)]; });
    n.axis = axis;
    n.split = cen[idx[mid]][size_t(axis)];
    const int l = buildNode(idx, b, mid, cen), r = buildNode(idx, mid, e, cen);
    n.left = l;
    n.right = r;
    n.leafEnd = int(leaves_.size());
    nodes_[size_t(ni)] = n;
    return ni;
}

void WorldCull::build(const std::vector<map::Tri> &tris,
                      const std::vector<map::Texture> &tex,
                      std::vector<uint32_t> &order) {
    tris_ = &tris;
    nodes_.clear();
    leaves_.clear();
    leafRuns_.clear();
    leafTris_.clear();
    numTex_ = std::max<int>(1, int(tex.size()));
    texOpaque_.assign(size_t(numTex_), 1);
    for (size_t t = 0; t < tex.size(); ++t) {
        const auto &px = tex[t].rgba;
        for (size_t i = 3; i < px.size(); i += 4) {
            if (px[i] < 255) {
                texOpaque_[t] = 0;
                break;
            }
        }
    }
    order.assign(tris.size(), 0);
    order_.clear();
    sortedPos_.assign(tris.size(), 0);
    perTex_.assign(size_t(numTex_), {});
    visRuns_.clear();
    texRunBegin_.assign(size_t(numTex_) + 1, 0);
    if (tris.empty()) {
        return;
    }
    std::vector<std::array<float, 3>> cen(tris.size());
    std::vector<uint32_t> idx(tris.size());
    for (size_t i = 0; i < tris.size(); ++i) {
        idx[i] = uint32_t(i);
        for (int a = 0; a < 3; ++a) {
            cen[i][size_t(a)] = (tris[i].p[0][a] + tris[i].p[1][a] + tris[i].p[2][a]) * (1.f / 3.f);
        }
    }
    buildNode(idx, 0, idx.size(), cen);

    struct G {
        int tex;
        uint32_t leaf, runIdx;
    };

    std::vector<G> gs;
    for (uint32_t l = 0; l < leaves_.size(); ++l) {
        for (uint32_t r = leaves_[l].runBegin; r < leaves_[l].runEnd; ++r) {
            gs.push_back({leafRuns_[r].tex, l, r});
        }
    }
    std::sort(gs.begin(), gs.end(), [](const G &a, const G &b) {
        return a.tex != b.tex ? a.tex < b.tex : a.leaf < b.leaf;
    });
    uint32_t pos = 0;
    for (const G &g : gs) {
        LeafRun &lr = leafRuns_[g.runIdx];
        lr.first = pos;

        const Leaf &lf = leaves_[g.leaf];
        uint32_t off = 0;
        for (uint32_t r = lf.runBegin; r < g.runIdx; ++r) {
            off += leafRuns_[r].count;
        }
        for (uint32_t k = 0; k < lr.count; ++k) {
            const uint32_t tri = leafTris_[lf.triBegin + off + k];
            order[pos] = tri;
            sortedPos_[tri] = pos;
            ++pos;
        }
    }
    order_ = order;
    stats_ = Stats();
    stats_.leavesTotal = int(leaves_.size());
    stats_.trisTotal = int(tris.size());
}

bool WorldCull::project(const float p[3], float &x, float &y, float &w) const {
    const float *m = vp_;
    const float cx = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
    const float cy = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
    w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
    if (w < opt_.nearZ) {
        return false;
    }
    const float iw = 1.f / w;
    x = (cx * iw * 0.5f + 0.5f) * float(opt_.occW);
    y = (cy * iw * 0.5f + 0.5f) * float(opt_.occH);
    return true;
}

bool WorldCull::boxOccluded(const float mn[3], const float mx[3]) const {
    float sx0 = 1e30f, sy0 = 1e30f, sx1 = -1e30f, sy1 = -1e30f, nearest = 0.f;
    for (int c = 0; c < 8; ++c) {
        const float p[3] = {
            (c & 1) ? mx[0] : mn[0], (c & 2) ? mx[1] : mn[1], (c & 4) ? mx[2] : mn[2]};
        float x, y, w;
        if (!project(p, x, y, w)) {
            return false;
        }
        sx0 = std::min(sx0, x);
        sx1 = std::max(sx1, x);
        sy0 = std::min(sy0, y);
        sy1 = std::max(sy1, y);
        nearest = std::max(nearest, 1.f / w);
    }
    const int x0 = std::max(0, int(std::floor(sx0))), x1 = std::min(opt_.occW, int(std::ceil(sx1)));
    const int y0 = std::max(0, int(std::floor(sy0))), y1 = std::min(opt_.occH, int(std::ceil(sy1)));
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    const float need = nearest * 1.002f;
    for (int y = y0; y < y1; ++y) {
        const float *row = &depth_[size_t(y) * size_t(opt_.occW)];
        for (int x = x0; x < x1; ++x) {
            if (row[x] <= need) {
                return false;
            }
        }
    }
    return true;
}

void WorldCull::rasterOccluder(const float pa[3], const float pb[3], const float pc[3]) {
    float x[3], y[3], w[3];
    if (!project(pa, x[0], y[0], w[0]) || !project(pb, x[1], y[1], w[1]) ||
        !project(pc, x[2], y[2], w[2])) {
        return;
    }
    const float minx = std::min({x[0], x[1], x[2]}), maxx = std::max({x[0], x[1], x[2]});
    const float miny = std::min({y[0], y[1], y[2]}), maxy = std::max({y[0], y[1], y[2]});
    if ((maxx - minx) * (maxy - miny) < 6.f) {
        return;
    }
    int x0 = std::max(0, int(std::floor(minx))), x1 = std::min(opt_.occW, int(std::ceil(maxx)));
    int y0 = std::max(0, int(std::floor(miny))), y1 = std::min(opt_.occH, int(std::ceil(maxy)));
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
    if (std::fabs(area) < 1e-3f) {
        return;
    }
    if (area < 0.f) {
        std::swap(x[1], x[2]);
        std::swap(y[1], y[2]);
        std::swap(w[1], w[2]);
        area = -area;
    }

    float A[3], B[3], C[3];
    for (int i = 0; i < 3; ++i) {
        const int j = (i + 1) % 3;
        A[i] = -(y[j] - y[i]);
        B[i] = x[j] - x[i];
        C[i] = -(x[j] - x[i]) * y[i] + (y[j] - y[i]) * x[i];
    }

    const float iz0 = 1.f / w[0], iz1 = 1.f / w[1], iz2 = 1.f / w[2], inv = 1.f / area;
    const float gx = (A[1] * iz0 + A[2] * iz1 + A[0] * iz2) * inv,
                gy = (B[1] * iz0 + B[2] * iz1 + B[0] * iz2) * inv;
    const float c0 = (C[1] * iz0 + C[2] * iz1 + C[0] * iz2) * inv;
    for (int py = y0; py < y1; ++py) {
        float *row = &depth_[size_t(py) * size_t(opt_.occW)];
        for (int px = x0; px < x1; ++px) {
            bool full = true;
            for (int i = 0; i < 3 && full; ++i) {
                const float cx = A[i] >= 0.f ? float(px) : float(px + 1),
                            cy = B[i] >= 0.f ? float(py) : float(py + 1);
                if (A[i] * cx + B[i] * cy + C[i] < 0.f) {
                    full = false;
                }
            }
            if (!full) {
                continue;
            }
            const float cx = gx >= 0.f ? float(px) : float(px + 1),
                        cy = gy >= 0.f ? float(py) : float(py + 1);
            const float izMin = (gx * cx + gy * cy + c0) * 0.999f;
            if (izMin > row[px]) {
                row[px] = izMin;
            }
        }
    }
    ++stats_.occluderTris;
}

void WorldCull::cull(const float vp[16], const float eye[3], const Options &o) {
    const int tn = stats_.trisTotal, ln = stats_.leavesTotal;
    stats_ = Stats();
    stats_.trisTotal = tn;
    stats_.leavesTotal = ln;
    opt_ = o;
    std::memcpy(vp_, vp, sizeof vp_);
    for (int i = 0; i < 3; ++i) {
        eye_[i] = eye[i];
    }
    fr_.fromViewProj(vp);
    for (auto &v : perTex_) {
        v.clear();
    }
    if (nodes_.empty()) {
        visRuns_.clear();
        std::fill(texRunBegin_.begin(), texRunBegin_.end(), 0u);
        return;
    }
    const bool occ = o.occlusion && o.frustum && o.occW > 0 && o.occH > 0;
    if (occ) {
        depth_.assign(size_t(o.occW) * size_t(o.occH), 0.f);
    } else {
        depth_.clear();
    }
    auto addLeaf = [&](int li) {
        const Leaf &lf = leaves_[size_t(li)];
        for (uint32_t r = lf.runBegin; r < lf.runEnd; ++r) {
            perTex_[size_t(leafRuns_[r].tex)].push_back({leafRuns_[r].first, leafRuns_[r].count});
        }
        ++stats_.leavesVisible;
        stats_.trisVisible += int(lf.triCount);
    };
    if (!o.frustum) {
        for (int l = 0; l < int(leaves_.size()); ++l) {
            addLeaf(l);
        }
        stats_.leavesFrustum = stats_.leavesVisible;
    } else {
        struct Item {
            int node;
            bool inside;
        };

        Item stack[256];
        int sp = 0;
        stack[sp++] = {0, false};
        int occBudget = 600000;
        while (sp) {
            const Item it = stack[--sp];
            const Node &n = nodes_[size_t(it.node)];
            bool inside = it.inside;
            if (!inside) {
                const int c = fr_.classify(n.mn, n.mx);
                if (c == 0) {
                    continue;
                }
                inside = c == 2;
            }
            ++stats_.nodesTested;
            if (occ && boxOccluded(n.mn, n.mx)) {
                continue;
            }
            if (n.left < 0) {
                const int li = n.leafBegin;
                addLeaf(li);
                if (occ && occBudget > 0) {
                    const Leaf &lf = leaves_[size_t(li)];
                    for (uint32_t k = 0; k < lf.triCount; ++k) {
                        const map::Tri &t = (*tris_)[leafTris_[lf.triBegin + k]];
                        const int tx = (t.tex >= 0 && t.tex < numTex_) ? t.tex : 0;
                        if (!texOpaque_[size_t(tx)]) {
                            continue;
                        }
                        const int before = stats_.occluderTris;
                        rasterOccluder(t.p[0], t.p[1], t.p[2]);
                        if (stats_.occluderTris != before) {
                            occBudget -= 24;
                        }
                    }
                }
                continue;
            }
            const bool leftFirst = eye_[n.axis] < n.split;
            const int nearC = leftFirst ? n.left : n.right, farC = leftFirst ? n.right : n.left;
            stack[sp++] = {farC, inside};
            stack[sp++] = {nearC, inside};
        }
        if (occ) {
            int cnt = 0;
            Item st2[256];
            int s2 = 0;
            st2[s2++] = {0, false};
            while (s2) {
                const Item it = st2[--s2];
                const Node &n = nodes_[size_t(it.node)];
                bool inside = it.inside;
                if (!inside) {
                    const int c = fr_.classify(n.mn, n.mx);
                    if (c == 0) {
                        continue;
                    }
                    inside = c == 2;
                }
                if (n.left < 0) {
                    ++cnt;
                    continue;
                }
                st2[s2++] = {n.right, inside};
                st2[s2++] = {n.left, inside};
            }
            stats_.leavesFrustum = cnt;
        } else {
            stats_.leavesFrustum = stats_.leavesVisible;
        }
    }

    visRuns_.clear();
    for (int t = 0; t < numTex_; ++t) {
        texRunBegin_[size_t(t)] = uint32_t(visRuns_.size());
        auto &v = perTex_[size_t(t)];
        std::sort(v.begin(), v.end(), [](const Run &a, const Run &b) { return a.first < b.first; });
        for (const Run &r : v) {
            if (visRuns_.size() > texRunBegin_[size_t(t)] &&
                visRuns_.back().first + visRuns_.back().count == r.first) {
                visRuns_.back().count += r.count;
            } else {
                visRuns_.push_back(r);
            }
        }
    }
    texRunBegin_[size_t(numTex_)] = uint32_t(visRuns_.size());
}

bool WorldCull::boxVisible(const float mn[3], const float mx[3]) const {
    if (!opt_.frustum) {
        return true;
    }
    if (fr_.classify(mn, mx) == 0) {
        return false;
    }
    if (!depth_.empty() && boxOccluded(mn, mx)) {
        return false;
    }
    return true;
}

} // namespace wc
