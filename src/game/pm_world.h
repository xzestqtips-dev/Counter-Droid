#pragma once
#include <vector>

// Minimal collision world for pm_shared: solid axis-aligned boxes (world units = GoldSrc units).
// Stand-in for the engine's BSP hulls until a BSP loader exists.
struct Box { float mn[3], mx[3]; };

// Static triangle soup (map geometry) with a 2D grid for broad-phase. Triangles are two-sided and have no volume:
// a hull is blocked as soon as it would overlap one, which is what keeps it out of walls/floors.
struct CollTri { float p[3][3]; float n[3]; char surf = 'C'; };   // surf: CS material letter (C concrete, M metal, D dirt, ...)
struct TriCollider {
    std::vector<CollTri> tris;
    float cell = 128.f, org[2] = {0, 0};
    int gw = 0, gh = 0;
    std::vector<std::vector<int>> grid;
    mutable std::vector<unsigned> stamp; mutable unsigned frame = 0;
    void clear() { tris.clear(); grid.clear(); gw = gh = 0; }
    void add(const float* a, const float* b, const float* c, char surf = 'C');
    // Surface letter of the highest floor-ish triangle under (x, y) between zTop and zBottom (0 = none): what the feet stand on.
    char surfaceBelow(float x, float y, float zTop, float zBottom) const;
    // Surface letter of the triangle closest to p within tol units (0 = none): what a bullet just hit.
    char surfaceNear(const float* p, float tol) const;
    void build();                                   // call after the last add()
    bool empty() const { return tris.empty(); }
    template <class F> void query(float x0, float y0, float x1, float y1, F&& fn) const;
};

// A moving player / bot hull. Only movement (pm_shared traces) sees these; bullets and decals use sweepWorld(), which ignores them.
struct ActorBox { Box box; int id; };
constexpr int kActorPlayer = 0;                      // actor id of the human player; bots use 1, 2, ...

struct PmWorld {
    std::vector<Box> boxes;
    std::vector<ActorBox> actors;                    // refreshed by Game every tick
    std::vector<Box> waterVols, ladderVols;          // map volumes (maps/<name>.cfg: water / ladder lines): contents for pm_shared's swimming and ladder code
    bool actorsSolid = false;                        // false: bodies never block pm_shared traces (Game pushes overlapping actors apart instead, so nobody wedges)
    TriCollider mesh;                                // map triangles (empty = box test level only)
    void addBox(float x0, float y0, float z0, float x1, float y1, float z1);
    void buildTestLevel();    // floor (top z=0), wall, 8-unit stairs, 16/24-unit ledges, a 50-unit-high crawl space
};

struct SweepResult {
    bool allsolid = false, startsolid = false;
    float fraction = 1.f, endpos[3] = {}, normal[3] = {};
    bool hit = false;
    char surf = 0;           // material letter of the map triangle a point-hull ray hit (0 = unknown / box world)
};

SweepResult sweepBox(const PmWorld& w, const float* start, const float* end,
                     const float* hullMin, const float* hullMax);
// Boxes + map triangles. Use this everywhere (sweepBox alone ignores the map).
SweepResult sweepWorld(const PmWorld& w, const float* start, const float* end,
                       const float* hullMin, const float* hullMax);
// Same as sweepWorld plus the actor hulls, skipping the actor `selfId` (-1 = skip none). Used for player / bot movement.
SweepResult sweepMove(const PmWorld& w, const float* start, const float* end,
                      const float* hullMin, const float* hullMax, int selfId);
bool pointSolid(const PmWorld& w, const float* p);
