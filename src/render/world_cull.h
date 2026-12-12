#pragma once
// Visibility culling for the static map, the way a Unity-style renderer does it, with no GL and no SDL (so it is unit-testable):
//   1. BVH over the triangle soup (leaves of <= kLeafTris triangles, children ordered so a DFS numbers the leaves).
//   2. Hierarchical frustum culling: a node fully outside is dropped with its whole subtree, one fully inside skips further plane tests.
//   3. Software occlusion culling (Unity's baked occlusion, but dynamic): the BVH is walked front to back; each node's box is tested
//      against a small conservative depth buffer, and every leaf that survives rasterises its large opaque triangles into that buffer
//      as occluders. The buffer only records pixels an occluder covers *completely*, at the occluder's farthest depth there, and a box
//      is dropped only when the whole of its screen rectangle is covered by something nearer than its nearest point. It can therefore
//      keep things it did not need to (never hide something visible).
//   4. The surviving leaves are bucketed by texture ("material") into runs of the texture-sorted vertex order, which the renderer
//      turns into one indexed draw per texture.
// Triangle order: build() returns `order` (sorted position -> original triangle index), grouped by (texture, leaf); the renderer
// uploads vertices in that order, so run.first / run.count address triangles by their sorted position.
#include <array>
#include <cstdint>
#include <vector>
#include "map/map.h"

namespace wc {

#ifndef CS16_LEAF_TRIS
#define CS16_LEAF_TRIS 16
#endif
constexpr int kLeafTris = CS16_LEAF_TRIS;

struct Run { uint32_t first, count; };          // consecutive triangles (sorted positions) of one texture

struct Stats {
    int leavesTotal = 0, leavesVisible = 0;      // after frustum + occlusion
    int leavesFrustum = 0;                       // survived the frustum alone
    int trisTotal = 0, trisVisible = 0;
    int nodesTested = 0, occluderTris = 0;
};

struct Frustum {
    float pl[6][4];                              // n.xyz * p + d >= 0 is inside (not normalised)
    void fromViewProj(const float vp[16]);       // column-major, as GL
    // 0 = outside, 1 = intersecting, 2 = fully inside
    int classify(const float mn[3], const float mx[3]) const;
};

class WorldCull {
public:
    // Builds the BVH and the sorted triangle order. Returns the order (sorted position -> original triangle index).
    void build(const std::vector<map::Tri>& tris, const std::vector<map::Texture>& tex, std::vector<uint32_t>& order);
    bool built() const { return !nodes_.empty(); }

    struct Options { bool frustum = true, occlusion = true; int occW = 128, occH = 72; float nearZ = 2.f; };
    // Culls for one camera. After the call, runs(t) lists the visible triangle runs of texture t. VP is the full view-projection matrix
    // (column-major), eye the camera position.
    void cull(const float vp[16], const float eye[3], const Options& o);

    int numTextures() const { return int(texRunBegin_.size()) - 1 < 0 ? 0 : int(texRunBegin_.size()) - 1; }
    const Run* runsBegin(int tex) const { return visRuns_.data() + texRunBegin_[size_t(tex)]; }
    const Run* runsEnd(int tex) const { return visRuns_.data() + texRunBegin_[size_t(tex) + 1]; }
    const Stats& stats() const { return stats_; }

    // Box tests against the *current* occlusion buffer (valid after cull()), for dynamic objects: false = certainly not visible.
    bool boxVisible(const float mn[3], const float mx[3]) const;

private:
    struct Node { float mn[3], mx[3]; int left = -1, right = -1; int leafBegin = 0, leafEnd = 0; int axis = 0; float split = 0; };
    struct Leaf { uint32_t runBegin, runEnd; uint32_t triBegin, triCount; };   // runs in leafRuns_ ; tris in `tris_` (original indices)
    struct LeafRun { int tex; uint32_t first, count; };
    int buildNode(std::vector<uint32_t>& idx, size_t b, size_t e, const std::vector<std::array<float, 3>>& cen);
    bool project(const float p[3], float& x, float& y, float& w) const;
    bool boxOccluded(const float mn[3], const float mx[3]) const;
    void rasterOccluder(const float a[3], const float b[3], const float c[3]);

    const std::vector<map::Tri>* tris_ = nullptr;
    std::vector<uint8_t> texOpaque_;
    std::vector<Node> nodes_;
    std::vector<Leaf> leaves_;
    std::vector<LeafRun> leafRuns_;
    std::vector<uint32_t> leafTris_;             // original triangle indices, leaf by leaf
    std::vector<uint32_t> order_;                // sorted position -> original triangle
    std::vector<uint32_t> sortedPos_;            // original triangle -> sorted position
    int numTex_ = 0;
    // per-frame
    std::vector<Run> visRuns_; std::vector<uint32_t> texRunBegin_;
    std::vector<std::vector<Run>> perTex_;
    float vp_[16] = {}; float eye_[3] = {}; Frustum fr_; Options opt_;
    std::vector<float> depth_;                   // 1/w of the farthest occluder that fully covers the pixel; 0 = nothing
    Stats stats_;
};

} // namespace wc
