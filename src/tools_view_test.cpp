// Headless check of the CS 1.6 client view (view bob + stair smoothing): ./build/view_test
#include "game/viewcalc.h"
#include <cmath>
#include <cstdio>
static int fails = 0;
#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        bool ok_ = (cond);                                                                         \
        printf("%s ", ok_ ? "PASS" : "FAIL");                                                      \
        printf(__VA_ARGS__);                                                                       \
        printf("\n");                                                                              \
        if (!ok_) ++fails;                                                                         \
    } while (0)

int main() {
    const float dt = 1.f / 100.f;
    {
        viewcalc::ViewCalc v;
        double t = 0;
        float o[3] = {0, 0, 36}, still[3] = {0, 0, 0};
        for (int i = 0; i < 300; ++i) {
            v.update(t += dt, dt, o, still, true);
        }
        CHECK(std::fabs(v.bob()) < 1e-6f, "no bob while standing still");
    }
    {
        viewcalc::ViewCalc v;
        double t = 0;
        float o[3] = {0, 0, 36}, run[3] = {250, 0, 0};
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < 400; ++i) {
            v.update(t += dt, dt, o, run, true);
            lo = std::min(lo, v.bob());
            hi = std::max(hi, v.bob());
        }
        // 250 * 0.01 = 2.5: bob = 2.5 * (0.3 + 0.7 sin) -> -1.0 .. 2.5
        CHECK(std::fabs(hi - 2.5f) < 0.05f, "run bob peaks at 2.5 (%.3f)", hi);
        CHECK(std::fabs(lo + 1.0f) < 0.05f, "run bob troughs at -1.0 (%.3f)", lo);
        // airborne: bob keeps its last value, no update
        const float held = v.bob();
        float air[3] = {250, 0, 100};
        for (int i = 0; i < 50; ++i) {
            v.update(t += dt, dt, o, air, false);
        }
        CHECK(v.bob() == held, "bob is held in the air");
        // clamp
        viewcalc::ViewCalc w;
        float fast[3] = {3000, 0, 0};
        double t2 = 0;
        float mx = -1e9f, mn = 1e9f;
        for (int i = 0; i < 400; ++i) {
            w.update(t2 += dt, dt, o, fast, true);
            mx = std::max(mx, w.bob());
            mn = std::min(mn, w.bob());
        }
        CHECK(mx <= 4.f && mn >= -7.f, "bob clamped to [-7, 4] (%.2f..%.2f)", mn, mx);
    }
    {
        viewcalc::ViewCalc v;
        double t = 0;
        float o[3] = {0, 0, 36}, z[3] = {0, 0, 0};
        v.update(t += dt, dt, o, z, true);
        o[2] += 18.f; // step up a stair / stand up from a duck
        v.update(t += dt, dt, o, z, true);
        CHECK(std::fabs(v.eyeLag() + (18.f - 1.5f)) < 0.01f, "view trails a step by 16.5 after 10 ms (%.3f)", v.eyeLag());
        for (int i = 0; i < 5; ++i) {
            v.update(t += dt, dt, o, z, true);
        }
        CHECK(std::fabs(v.eyeLag() + 9.f) < 0.01f, "halfway after 60 ms (%.3f)", v.eyeLag());
        for (int i = 0; i < 20; ++i) {
            v.update(t += dt, dt, o, z, true);
        }
        CHECK(v.eyeLag() == 0.f, "view caught up after ~0.12 s of 150 u/s (%.3f)", v.eyeLag());
        o[2] -= 18.f; // step down is instant
        v.update(t += dt, dt, o, z, true);
        CHECK(v.eyeLag() == 0.f, "stepping down is not smoothed");
        o[2] += 200.f; // teleport / respawn
        v.update(t += dt, dt, o, z, true);
        CHECK(v.eyeLag() == 0.f, "teleport snaps");
        o[2] += 5.f; // jump up in the air: no smoothing
        v.update(t += dt, dt, o, z, false);
        CHECK(v.eyeLag() == 0.f, "no smoothing off the ground");
        viewcalc::ViewCalc big;
        double t3 = 0;
        float p[3] = {0, 0, 0};
        big.update(t3 += dt, dt, p, z, true);
        p[2] = 40.f / 2.f; // 20 up in one frame, still a step: clamped to 18 behind
        big.update(t3 += dt, dt, p, z, true);
        CHECK(big.eyeLag() >= -18.01f, "lag never exceeds 18 (%.3f)", big.eyeLag());
    }
    printf(fails ? "FAILED (%d)\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
