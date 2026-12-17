#include "game/brass.h"
#include "game/pm_world.h"
#include <cmath>
#include <cstdio>
static int fails = 0;
#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        bool ok_ = (cond);                                                                         \
        printf("%s ", ok_ ? "PASS" : "FAIL");                                                      \
        printf(__VA_ARGS__);                                                                       \
        printf("\n");                                                                              \
        if (!ok_)                                                                                  \
            ++fails;                                                                               \
    } while (0)

int main() {
    using brass::Shell;
    using I = cs::Id;
    CHECK(brass::shellFor(I::USP) == Shell::Pistol && brass::shellFor(I::Deagle) == Shell::Pistol,
          "pistols throw pistol casings");
    CHECK(brass::shellFor(I::AK47) == Shell::Rifle && brass::shellFor(I::M249) == Shell::Rifle,
          "rifles throw rifle casings");
    CHECK(brass::shellFor(I::AWP) == Shell::Big && brass::shellFor(I::Scout) == Shell::Big &&
              brass::shellFor(I::G3SG1) == Shell::Big,
          "AWP/Scout/G3SG1 throw big casings");
    CHECK(brass::shellFor(I::M3) == Shell::Shotgun && brass::shellFor(I::XM1014) == Shell::Shotgun,
          "shotguns throw shells");
    CHECK(brass::shellFor(I::Knife) == Shell::None && brass::shellFor(I::HEGrenade) == Shell::None,
          "knife/grenades throw nothing");

    PmWorld w;
    w.addBox(-2000, -2000, -20, 2000, 2000, 0);
    brass::TraceFn trace = [&](const float a[3], const float b[3], brass::Hit &h) {
        const float z[3] = {0, 0, 0};
        SweepResult r = sweepWorld(w, a, b, z, z);
        if (!r.hit && !r.startsolid) {
            return false;
        }
        h.fraction = r.startsolid ? 0.f : r.fraction;
        for (int i = 0; i < 3; ++i) {
            h.endpos[i] = r.endpos[i];
            h.normal[i] = r.normal[i];
        }
        return true;
    };

    brass::Sim sim;
    sim.setSeed(7);
    const float port[3] = {-200, 0, 40}, pv[3] = {0, 0, 0}, f[3] = {1, 0, 0}, r[3] = {0, -1, 0},
                u[3] = {0, 0, 1};
    sim.eject(Shell::Rifle, port, pv, f, r, u, 0.f);
    CHECK(sim.casings().size() == 1, "one casing spawned");
    const brass::Casing c0 = sim.casings()[0];
    CHECK(c0.vel[0] > 24.f && c0.vel[0] < 26.f, "forward kick 25 (got %.1f)", c0.vel[0]);
    CHECK(c0.vel[1] < -49.f && c0.vel[1] > -71.f, "thrown right 50..70 (got %.1f)", c0.vel[1]);
    CHECK(c0.vel[2] > 99.f && c0.vel[2] < 151.f, "thrown up 100..150 (got %.1f)", c0.vel[2]);

    bool finite = true;
    float minz = 1e9f;
    for (int i = 0; i < 100; ++i) {
        sim.update(1.f / 60.f, trace);
        for (const auto &c : sim.casings()) {
            for (float x : c.pos) {
                finite = finite && std::isfinite(x);
            }
            minz = std::fmin(minz, c.pos[2]);
        }
        if (i == 99) {
            break;
        }
    }
    CHECK(finite, "positions stay finite");
    CHECK(minz > -0.5f, "never sinks through the floor (min z %.3f)", minz);
    CHECK(sim.casings().size() == 1 && sim.casings()[0].resting,
          "casing came to rest within ~1.7 s");
    if (!sim.casings().empty()) {
        const brass::Casing &c = sim.casings()[0];
        CHECK(std::fabs(c.pos[2] - (brass::shellRadius(Shell::Rifle) + 0.05f)) < 0.4f,
              "rests on the floor (z %.2f)",
              c.pos[2]);
        CHECK(c.pos[0] > -200.f && std::fabs(c.pos[1]) > 5.f,
              "landed ahead and to the right (%.1f, %.1f)",
              c.pos[0],
              c.pos[1]);
        CHECK(c.ang[0] == 0.f, "lies flat (pitch %.1f)", c.ang[0]);
    }
    auto bounces = sim.takeBounces();
    CHECK(!bounces.empty(), "bounce events emitted (%zu)", bounces.size());
    CHECK(sim.takeBounces().empty(), "takeBounces drains");

    for (int i = 0; i < 100; ++i) {
        sim.update(1.f / 60.f, trace);
    }
    CHECK(sim.casings().empty(), "casing removed after its 2.5 s life");

    brass::Casing c;
    c.age = 1.0f;
    CHECK(c.alpha() == 1.f, "full alpha early");
    c.age = brass::kLife - brass::kFade * 0.5f;
    CHECK(std::fabs(c.alpha() - 0.5f) < 1e-4, "half alpha mid-fade");

    PmWorld w2;
    w2.addBox(100, -500, -10, 120, 500, 200);
    w2.addBox(-1000, -1000, -20, 1000, 1000, 0);
    brass::TraceFn t2 = [&](const float a[3], const float b[3], brass::Hit &h) {
        const float z[3] = {0, 0, 0};
        SweepResult rr = sweepWorld(w2, a, b, z, z);
        if (!rr.hit && !rr.startsolid) {
            return false;
        }
        h.fraction = rr.startsolid ? 0.f : rr.fraction;
        for (int i = 0; i < 3; ++i) {
            h.endpos[i] = rr.endpos[i];
            h.normal[i] = rr.normal[i];
        }
        return true;
    };
    brass::Sim s2;
    const float p2[3] = {90, 0, 50}, v2[3] = {900, 0, 0};
    s2.spawn(Shell::Pistol, p2, v2, 0.f);
    float maxx = -1e9f;
    for (int i = 0; i < 40; ++i) {
        s2.update(0.01f, t2);
        for (auto &cc : s2.casings()) {
            maxx = std::fmax(maxx, cc.pos[0]);
        }
    }
    CHECK(maxx < 100.5f, "fast casing does not pass through a wall (max x %.2f)", maxx);

    brass::Sim s3;
    const float p3[3] = {110, 0, 50}, v3[3] = {0, 0, 0};
    s3.spawn(Shell::Pistol, p3, v3, 0.f);
    s3.update(0.02f, t2);
    s3.update(0.02f, t2);
    CHECK(s3.casings().empty(), "casing spawned inside a wall is discarded");

    printf(fails ? "\n%d FAILED\n" : "\nall brass checks passed\n", fails);
    return fails ? 1 : 0;
}
