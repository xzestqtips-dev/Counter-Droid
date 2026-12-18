#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include "map/map.h"

// Fingerprint stored in front of a pre-baked nav graph (assets/cstrike/maps/<name>.ngr).
// Coarse on purpose (integer counts and rounded bounds) so that float differences between
// compilers or CPUs cannot make a valid file look stale. A mismatch only means the graph is
// built at load time as before.
namespace nav {
inline std::vector<int32_t> mapSignature(const map::Map& m) {
    std::vector<int32_t> s;
    s.push_back(0x4e475231); // "NGR1"
    int32_t solid = 0;
    for (const map::Tri& t : m.tris()) {
        solid += t.solid ? 1 : 0;
    }
    s.push_back(solid);
    s.push_back(int32_t(m.spawns().size()));
    for (int k = 0; k < 3; ++k) {
        s.push_back(int32_t(std::lround(m.mins()[k])));
    }
    for (int k = 0; k < 3; ++k) {
        s.push_back(int32_t(std::lround(m.maxs()[k])));
    }
    return s;
}
} // namespace nav
