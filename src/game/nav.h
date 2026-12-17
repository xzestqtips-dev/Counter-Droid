#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "game/pm_world.h"

namespace nav {
enum : uint8_t { kJump = 1, kDrop = 2 };

enum : uint8_t { kSpotCover = 1, kSpotGoodSniper = 2, kSpotIdealSniper = 4, kSpotExposed = 8 };

struct Edge {
    int to;
    float cost;
    uint8_t flags;
};

struct Node {
    float p[3];
};

class Knowledge {
public:
    void reset(int n) {
        seen_.assign(size_t(n < 0 ? 0 : n), 0);
        count_ = 0;
    }

    bool known(int i) const {
        return i >= 0 && size_t(i) < seen_.size() && seen_[size_t(i)];
    }

    bool mark(int i) {
        if (i < 0 || size_t(i) >= seen_.size() || seen_[size_t(i)]) {
            return false;
        }
        seen_[size_t(i)] = 1;
        ++count_;
        return true;
    }

    int count() const {
        return count_;
    }

    int size() const {
        return int(seen_.size());
    }

    float fraction() const {
        return seen_.empty() ? 0.f : float(count_) / float(seen_.size());
    }

private:
    std::vector<uint8_t> seen_;
    int count_ = 0;
};

class Graph {
public:
    void build(const PmWorld &w,
               const float mins[3],
               const float maxs[3],
               const std::vector<std::array<float, 3>> &seeds,
               float cell = 32.f);

    bool ready() const {
        return !nodes_.empty();
    }

    bool applyMesh(const std::vector<uint8_t> &data, float scale, const float off[3]);

    const std::vector<int> &spots() const {
        return spots_;
    }

    const std::vector<uint8_t> &spotFlags() const {
        return spotFlags_;
    }

    int count() const {
        return int(nodes_.size());
    }

    int edgeCount() const;

    const Node &node(int i) const {
        return nodes_[size_t(i)];
    }

    const std::vector<Edge> &edges(int i) const {
        return adj_[size_t(i)];
    }

    int nearest(const float p[3], float maxDist = 100.f) const;
    void nearby(const float p[3], float r, float dz, std::vector<int> &out) const;
    bool findPath(int from, int to, std::vector<int> &out) const;
    uint8_t edgeFlags(int a, int b) const;

    double buildMs() const {
        return buildMs_;
    }

    std::vector<uint8_t> serialize() const;
    bool deserialize(const std::vector<uint8_t> &d);

private:
    std::vector<Node> nodes_;
    std::vector<int> spots_;
    std::vector<uint8_t> spotFlags_;
    std::vector<std::vector<Edge>> adj_;
    std::vector<int> colStart_;
    int nx_ = 0, ny_ = 0;
    float cell_ = 32.f, ox_ = 0, oy_ = 0;
    double buildMs_ = 0;

    int col(int ix, int iy) const {
        return iy * nx_ + ix;
    }
};
} // namespace nav
