#pragma once
// Bot navigation graph, generated from the map's own collision (the supplied CS 1.6 .nav does not match this converted map).
// Walkable floor points on a grid (several layers per column), linked by edges a player can walk / jump / drop along, verified
// with the same hull sweeps pm_shared uses. Only the part connected both ways to the spawn points is kept.
#include <array>
#include <cstdint>
#include <vector>
#include "game/pm_world.h"

namespace nav {
enum : uint8_t { kJump = 1, kDrop = 2 };
// CS 1.6 hiding spot flags (HidingSpot::Flags in the .nav): the bits of spotFlags()
enum : uint8_t { kSpotCover = 1, kSpotGoodSniper = 2, kSpotIdealSniper = 4, kSpotExposed = 8 };
struct Edge { int to; float cost; uint8_t flags; };
struct Node { float p[3]; };                      // p = player origin (hull centre) when standing on that spot

// Which graph nodes a group has discovered (walked past). One of these is shared by everybody on a team.
class Knowledge {
public:
    void reset(int n) { seen_.assign(size_t(n < 0 ? 0 : n), 0); count_ = 0; }
    bool known(int i) const { return i >= 0 && size_t(i) < seen_.size() && seen_[size_t(i)]; }
    bool mark(int i) { if (i < 0 || size_t(i) >= seen_.size() || seen_[size_t(i)]) return false; seen_[size_t(i)] = 1; ++count_; return true; }
    int count() const { return count_; }
    int size() const { return int(seen_.size()); }
    float fraction() const { return seen_.empty() ? 0.f : float(count_) / float(seen_.size()); }
private:
    std::vector<uint8_t> seen_; int count_ = 0;
};

class Graph {
public:
    // seeds: points near the spawns (dropped onto the floor); the graph is trimmed to what is connected both ways with them.
    void build(const PmWorld& w, const float mins[3], const float maxs[3], const std::vector<std::array<float, 3>>& seeds, float cell = 32.f);
    bool ready() const { return !nodes_.empty(); }
    // CS 1.6 .nav (version 5) on top of the generated graph: routes prefer the mesh's areas, its hiding spots become places to hold.
    // The graph's own edges stay (they are verified against this map's collision). false = not a readable mesh.
    bool applyMesh(const std::vector<uint8_t>& data, float scale, const float off[3]);
    const std::vector<int>& spots() const { return spots_; }
    const std::vector<uint8_t>& spotFlags() const { return spotFlags_; }     // parallel to spots(): kSpot* bits
    int count() const { return int(nodes_.size()); }
    int edgeCount() const;
    const Node& node(int i) const { return nodes_[size_t(i)]; }
    const std::vector<Edge>& edges(int i) const { return adj_[size_t(i)]; }
    int nearest(const float p[3], float maxDist = 100.f) const;      // node index or -1
    void nearby(const float p[3], float r, float dz, std::vector<int>& out) const;   // every node within r (flat) and dz (height) of p
    bool findPath(int from, int to, std::vector<int>& out) const;    // A*: node indices from..to, false = no route
    uint8_t edgeFlags(int a, int b) const;
    double buildMs() const { return buildMs_; }
    // The built graph (before applyMesh) as bytes, so the slow grid sweep only runs once per map version. deserialize() is bounds-checked: false = not usable.
    std::vector<uint8_t> serialize() const;
    bool deserialize(const std::vector<uint8_t>& d);
private:
    std::vector<Node> nodes_;
    std::vector<int> spots_; std::vector<uint8_t> spotFlags_;
    std::vector<std::vector<Edge>> adj_;
    std::vector<int> colStart_;                   // CSR over grid columns (nodes are stored column by column)
    int nx_ = 0, ny_ = 0; float cell_ = 32.f, ox_ = 0, oy_ = 0;
    double buildMs_ = 0;
    int col(int ix, int iy) const { return iy * nx_ + ix; }
};
}  // namespace nav
