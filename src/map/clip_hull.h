#pragma once
#include <cstdint>
#include <vector>

namespace map {

// GoldSrc clipnode tree of the world model. The player hulls (hull 1 standing, hull 3 ducking) are
// already grown by the player's box, so a point trace through them is a box trace. They also hold
// the invisible `clip` brushes, which have no faces and so never show up in the triangle list.
struct ClipHulls {
    std::vector<float> planes;   // nx ny nz dist
    std::vector<int32_t> nodes;  // plane, child0, child1 (a child < 0 is a leaf contents)
    int head[2] = {-1, -1};      // [0] hull 1 (standing), [1] hull 3 (ducking)

    bool valid() const { return head[0] >= 0 && head[1] >= 0; }
};

} // namespace map
