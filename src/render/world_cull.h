#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "map/map.h"

namespace wc {

#ifndef CS16_LEAF_TRIS
#define CS16_LEAF_TRIS 16
#endif
constexpr int kLeafTris = CS16_LEAF_TRIS;

struct Run {
    uint32_t first, count;
};

struct Stats {
    int leavesTotal = 0, leavesVisible = 0;
    int leavesFrustum = 0;
    int trisTotal = 0, trisVisible = 0;
    int nodesTested = 0, occluderTris = 0;
};

struct Frustum {
    float pl[6][4];
    void fromViewProj(const float vp[16]);

    int classify(const float mn[3], const float mx[3]) const;
};

class WorldCull {
public:
    void build(const std::vector<map::Tri> &tris,
               const std::vector<map::Texture> &tex,
               std::vector<uint32_t> &order);

    bool built() const {
        return !nodes_.empty();
    }

    struct Options {
        bool frustum = true, occlusion = true;
        int occW = 128, occH = 72;
        float nearZ = 2.f;
    };

    void cull(const float vp[16], const float eye[3], const Options &o);

    int numTextures() const {
        return int(texRunBegin_.size()) - 1 < 0 ? 0 : int(texRunBegin_.size()) - 1;
    }

    const Run *runsBegin(int tex) const {
        return visRuns_.data() + texRunBegin_[size_t(tex)];
    }

    const Run *runsEnd(int tex) const {
        return visRuns_.data() + texRunBegin_[size_t(tex) + 1];
    }

    const Stats &stats() const {
        return stats_;
    }

    bool boxVisible(const float mn[3], const float mx[3]) const;

private:
    struct Node {
        float mn[3], mx[3];
        int left = -1, right = -1;
        int leafBegin = 0, leafEnd = 0;
        int axis = 0;
        float split = 0;
    };

    struct Leaf {
        uint32_t runBegin, runEnd;
        uint32_t triBegin, triCount;
    };

    struct LeafRun {
        int tex;
        uint32_t first, count;
    };

    int buildNode(std::vector<uint32_t> &idx,
                  size_t b,
                  size_t e,
                  const std::vector<std::array<float, 3>> &cen);
    bool project(const float p[3], float &x, float &y, float &w) const;
    bool boxOccluded(const float mn[3], const float mx[3]) const;
    void rasterOccluder(const float a[3], const float b[3], const float c[3]);

    const std::vector<map::Tri> *tris_ = nullptr;
    std::vector<uint8_t> texOpaque_;
    std::vector<Node> nodes_;
    std::vector<Leaf> leaves_;
    std::vector<LeafRun> leafRuns_;
    std::vector<uint32_t> leafTris_;
    std::vector<uint32_t> order_;
    std::vector<uint32_t> sortedPos_;
    int numTex_ = 0;

    std::vector<Run> visRuns_;
    std::vector<uint32_t> texRunBegin_;
    std::vector<std::vector<Run>> perTex_;
    float vp_[16] = {};
    float eye_[3] = {};
    Frustum fr_;
    Options opt_;
    std::vector<float> depth_;
    Stats stats_;
};

} // namespace wc
