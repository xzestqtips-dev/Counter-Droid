#pragma once
#include <vector>
#include "map/clip_hull.h"

struct Box {
    float mn[3], mx[3];
};

struct CollTri {
    float p[3][3];
    float n[3];
    char surf = 'C';
    int src = -1; // index in the map's triangle list, for telling which brush a bullet hit
};

struct TriCollider {
    std::vector<CollTri> tris;
    float cell = 128.f, org[2] = {0, 0};
    int gw = 0, gh = 0;
    std::vector<std::vector<int>> grid;
    mutable std::vector<unsigned> stamp;
    mutable unsigned frame = 0;

    void clear() {
        tris.clear();
        grid.clear();
        gw = gh = 0;
    }

    void add(const float* a, const float* b, const float* c, char surf = 'C', int src = -1);

    char surfaceBelow(float x, float y, float zTop, float zBottom) const;

    char surfaceNear(const float* p, float tol) const;
    void build();

    bool empty() const { return tris.empty(); }
    template <class F> void query(float x0, float y0, float x1, float y1, F&& fn) const;
};

struct ActorBox {
    Box box;
    int id;
};

constexpr int kActorPlayer = 0;

struct PmWorld {
    std::vector<Box> boxes;
    std::vector<ActorBox> actors;
    std::vector<Box> waterVols, ladderVols;
    bool actorsSolid = false;
    TriCollider mesh;
    map::ClipHulls clip; // BSP player hulls: exact collision incl. clip brushes (empty without a BSP)
    void addBox(float x0, float y0, float z0, float x1, float y1, float z1);
    void buildTestLevel();
};

struct SweepResult {
    bool allsolid = false, startsolid = false;
    float fraction = 1.f, endpos[3] = {}, normal[3] = {};
    bool hit = false;
    char surf = 0;
    int tri = -1; // map triangle a point trace hit, if known
};

SweepResult sweepBox(const PmWorld& w, const float* start, const float* end, const float* hullMin,
                     const float* hullMax);

SweepResult sweepWorld(const PmWorld& w, const float* start, const float* end, const float* hullMin,
                       const float* hullMax);

SweepResult sweepMove(const PmWorld& w, const float* start, const float* end, const float* hullMin,
                      const float* hullMax, int selfId);
bool pointSolid(const PmWorld& w, const float* p);
