#ifndef WEAPON_TEST_NO_GAME
#include "game/game.h"
#endif
#include "game/weapons.h"
#include <cmath>
#include <cstdio>
using namespace cs;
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
static const double DT = 0.01;

struct Sim {
    Arsenal a;
    Events ev;
    PlayerInput in;
    double t = 0;
    int shots = 0;
    std::vector<ShotEvent> log;

    explicit Sim(Id id) {
        a.setSeed(1234);
        a.give(id);
        in.eye = {0, 0, 64};
        run(1.0);
    }

    void run(double secs) {
        for (int i = 0, n = int(secs / DT + .5); i < n; ++i) {
            step();
        }
    }

    void step() {
        t += DT;
        ev.clear();
        a.update(t, in, ev);
        shots += int(ev.shots.size());
        for (auto &s : ev.shots) {
            log.push_back(s);
        }
    }

    void press(bool atk) {
        in.attack = atk;
    }
};

int main() {
    {
        Sim s(Id::AK47);
        CHECK(s.a.clip() == 30 && s.a.reserve() == 90,
              "AK47 starts 30/90 (got %d/%d)",
              s.a.clip(),
              s.a.reserve());
        CHECK(std::fabs(s.a.maxSpeed() - 221) < .1f, "AK47 max speed 221");
        s.press(true);
        s.run(10.0 * 0.0955 + .02);
        s.press(false);
        CHECK(s.shots >= 10 && s.shots <= 11,
              "AK47 fires ~10 rounds in 0.955s (cycle .0955): %d",
              s.shots);
        CHECK(std::fabs(s.log[0].spread - 0.0275f * 0.2f) < 1e-4f,
              "AK47 first standing shot spread = 0.0275*0.2 = %.5f",
              s.log[0].spread);
        CHECK(std::fabs(s.a.punch().x) <= 5.75f + 1e-3f && s.a.punch().x < 0,
              "AK47 vertical punch stays within 5.75 deg: %.2f",
              s.a.punch().x);
    }
    {
        Sim s(Id::AK47);
        s.in.onGround = false;
        s.press(true);
        s.run(.2);
        CHECK(s.log[0].spread > .04f + .4f * .2f - 1e-3f,
              "AK47 in air: spread 0.04+0.4*acc = %.3f",
              s.log[0].spread);
    }
    {
        Sim s(Id::AK47);
        s.in.speed2D = 200;
        s.press(true);
        s.run(.2);
        CHECK(std::fabs(s.log[0].spread - (.04f + .07f * .2f) * kMovingSpreadScale) < 1e-4f,
              "AK47 running: (0.04+0.07*acc) * kMovingSpreadScale = %.4f",
              s.log[0].spread);
    }
    {
        Sim s(Id::AK47);
        s.press(true);
        s.run(4.0);
        CHECK(s.shots == 30 && s.a.clip() == 0,
              "AK47 empties 30 rounds (%d, clip %d)",
              s.shots,
              s.a.clip());
        s.press(false);
        s.in.reload = true;
        double t0 = s.t;
        while (!s.a.reloading() && s.t - t0 < 1) {
            s.run(.01);
        }
        s.in.reload = false;
        CHECK(s.a.reloading(), "reload starts after the empty-click delay (%.2fs)", s.t - t0);
        double r0 = s.t;
        s.run(2.3);
        CHECK(s.a.reloading(), "still reloading at 2.3s");
        while (s.a.reloading() && s.t - r0 < 5) {
            s.run(.01);
        }
        CHECK(std::fabs((s.t - r0) - 2.45) < .05 && s.a.clip() == 30 && s.a.reserve() == 60,
              "reload takes 2.45s: %.2fs, %d/%d",
              s.t - r0,
              s.a.clip(),
              s.a.reserve());
    }
    {
        Sim s(Id::USP);
        s.press(true);
        s.run(1.0);
        CHECK(s.shots == 1, "USP is semi-auto: holding fire gives 1 shot (%d)", s.shots);
        s.press(false);
        s.run(.3);
        s.press(true);
        s.run(.05);
        CHECK(s.shots == 2, "release + press fires again (%d)", s.shots);
        CHECK(s.log[0].damage == 34, "USP damage 34");
    }
    {
        Sim s(Id::USP);
        s.in.attack2 = true;
        s.run(.02);
        s.in.attack2 = false;
        CHECK(s.a.silenced(), "USP silencer attaches on +attack2");
        s.press(true);
        s.run(3.3);
        CHECK(s.log.size() == 1 && s.log[0].silenced && s.log[0].damage == 30,
              "silenced USP does 30 damage and cannot fire during the 3.13s attach");
    }
    {
        Sim s(Id::Glock18);
        s.in.attack2 = true;
        s.run(.02);
        s.in.attack2 = false;
        CHECK(s.a.burst(), "Glock toggles to burst");
        s.press(true);
        s.run(.3);
        s.press(false);
        CHECK(s.shots == 3, "Glock burst fires 3 rounds (%d)", s.shots);
    }
    {
        Sim s(Id::Famas);
        s.in.attack2 = true;
        s.run(.02);
        s.in.attack2 = false;
        s.press(true);
        s.run(.3);
        s.press(false);
        CHECK(s.shots == 3, "FAMAS burst fires 3 rounds (%d)", s.shots);
        CHECK(s.log[0].damage == 34 && s.log[1].damage == 30,
              "FAMAS burst: first round 34, follow-ups 30 (%g, %g)",
              s.log[0].damage,
              s.log[1].damage);
    }
    {
        Sim s(Id::Scout);
        s.in.attack2 = true;
        s.run(.02);
        s.in.attack2 = false;
        CHECK(s.a.fov() == 40, "Scout zoom 1 = fov 40");
        s.run(.4);
        s.in.attack2 = true;
        s.run(.02);
        s.in.attack2 = false;
        CHECK(s.a.fov() == 15, "Scout zoom 2 = fov 15");
        CHECK(std::fabs(s.a.maxSpeed() - 220) < .1f, "Scout scoped speed 220");
        s.run(.4);
        s.press(true);
        s.run(.05);
        s.press(false);
        CHECK(s.a.fov() == 90, "firing unscopes");
        s.run(1.4);
        CHECK(s.a.fov() == 15, "zoom resumes after the bolt cycle (fov %d)", s.a.fov());
    }
    {
        Sim s(Id::AWP);
        s.press(true);
        s.run(.05);
        CHECK(s.log.size() == 1 && s.log[0].damage == 115 &&
                  std::fabs(s.log[0].spread - .001f) < 1e-5f,
              "AWP: 115 dmg, standing unscoped spread .001 (%.4f)",
              s.log[0].spread);
    }
    {
        Sim s(Id::M3);
        s.press(true);
        s.run(.02);
        CHECK(s.log.size() == 1 && s.log[0].pellets == 9 &&
                  std::fabs(s.log[0].spread - .0675f) < 1e-5f,
              "M3 fires 9 pellets, cone .0675");
        s.press(false);
        s.run(1.0);
        for (int i = 0; i < 20 && s.a.clip() > 0; ++i) {
            s.press(true);
            s.run(.02);
            s.press(false);
            s.run(.9);
        }
        CHECK(s.a.clip() == 0, "M3 emptied");
        s.in.reload = true;
        s.run(.02);
        s.in.reload = false;
        double t0 = s.t;
        while (s.a.clip() < 8 && s.t - t0 < 10) {
            s.run(.01);
        }
        CHECK(s.a.clip() == 8 && (s.t - t0) > 4 && (s.t - t0) < 6.5,
              "M3 loads 8 shells one by one in %.2fs",
              s.t - t0);
    }
    {
        ShotEvent e{};
        e.id = Id::AK47;
        e.bullet = Bullet::B762;
        e.damage = 36;
        e.rangeMod = .98f;
        e.penetration = 2;
        e.distance = 8192;
        e.forward = {1, 0, 0};
        e.right = {0, -1, 0};
        e.up = {0, 0, 1};
        e.spread = 0;
        e.seed = 7;
        auto line = [](const Vec3 &a, const Vec3 &b, TraceHit &o) {
            const float xs[2] = {500, 900};
            float best = 2;
            int hit = -1;
            for (int i = 0; i < 2; ++i) {
                if (a.x < xs[i] + 1 && b.x > xs[i]) {
                    float f = (xs[i] - a.x) / (b.x - a.x);
                    if (f < best) {
                        best = f;
                        hit = i;
                    }
                }
            }
            if (hit < 0) {
                return false;
            }
            o = TraceHit{};
            o.fraction = best;
            o.endPos = {xs[hit], 0, 0};
            o.entity = hit == 1 ? 1 : -1;
            o.solidBsp = hit != 1;
            o.texture = 'W';
            return true;
        };
        float got = -1;
        fireBullets3(e, line, [&](int ent, float d, int, bool) {
            if (ent == 1) {
                got = d;
            }
        });
        CHECK(got > 0 && got < 36 * .98f,
              "AK (penetration 2) punches through a wooden wall and hits the target for reduced "
              "damage: %.0f",
              got);
        e.penetration = 1;
        got = -1;
        fireBullets3(e, line, [&](int ent, float d, int, bool) {
            if (ent == 1) {
                got = d;
            }
        });
        CHECK(got < 0, "penetration 1 stops at the first wall");
    }
#ifndef WEAPON_TEST_NO_GAME
    {
        Game g;
        g.init();
        UserCmd c;
        for (int i = 0; i < 120; ++i) {
            g.tick(c, .01f);
        }
        int before = g.arsenal().clip();
        c.fire = true;
        c.pitch = 0;
        g.tick(c, .01f);
        c.fire = false;
        CHECK(g.arsenal().current() == Id::AK47 && g.arsenal().clip() == before - 1,
              "Game: AK47 selected by default, trigger pull uses a round (%d -> %d)",
              before,
              g.arsenal().clip());
        CHECK(!g.shotLog().empty(), "Game: shot traced against the world");
        g.onCommand("slot2");
        CHECK(g.arsenal().current() == Id::USP, "Game: slot2 selects the pistol");
    }
#endif
    printf("%s\n", fails ? "SOME CHECKS FAILED" : "ALL WEAPON CHECKS PASSED");
    return fails ? 1 : 0;
}
