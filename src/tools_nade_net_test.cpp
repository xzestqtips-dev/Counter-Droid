#include <cmath>
#include <cstdio>
#include <deque>
#include <string>
#include "game/game.h"

static int g_fail = 0;

static void check(bool ok, const char *what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        ++g_fail;
    }
}

struct Pair {
    Game A, B;
    int actorAinB = 0, actorBinA = 0;
    double t = 0;
    float lat = 0.03f;
    std::deque<std::pair<double, Game::NetNade>> toB;
    std::vector<Game::NetNade> seen;
    bool dropBoom = false;

    void init(bool bCt) {
        for (Game *g : {&A, &B}) {
            g->init("", "", true);
            g->setNoBots(true);
        }
        A.newGame(true);
        B.newGame(bCt);
        A.setNetRole(1);
        A.setNetId(0);
        B.setNetRole(2);
        B.setNetId(1);
        A.setNetOut(true);
        B.setNetOut(true);
        actorBinA = A.addRemote(bCt, "B", bCt ? 4 : 0)->id;
        actorAinB = B.addRemote(true, "A", 4)->id;
        A.teleportPlayer(0, 0, 40, 0, 0);
        B.teleportPlayer(0, 400, 40, 0, 0);
        for (int i = 0; i < 100; ++i) {
            step(UserCmd{});
        }
        mirror();
    }

    void mirror() {
        const float *a = A.player().origin;
        const float *b = B.player().origin;
        const float z[3] = {0, 0, 0};
        B.setRemoteState(actorAinB, a, z, 0, 0, false, true, "hegrenade", true);
        A.setRemoteState(actorBinA, b, z, 0, 0, false, true, "knife", true);
    }

    void step(const UserCmd &cmdA, float dt = 0.01f) {
        A.tick(cmdA, dt);
        B.tick(UserCmd{}, dt);
        A.updateEffects(dt);
        B.updateEffects(dt);
        t += dt;
        for (const Game::NetNade &n : A.takeNetNades()) {
            seen.push_back(n);
            if (!(n.boom && dropBoom)) {
                toB.push_back({t + lat, n});
            }
        }
        while (!toB.empty() && toB.front().first <= t) {
            B.netNadeIn(actorAinB, toB.front().second, lat);
            toB.pop_front();
        }
        (void)B.takeNetNades();
    }

    void run(double secs, const UserCmd &c = UserCmd{}) {
        for (double s = 0; s < secs; s += 0.01) {
            step(c);
        }
    }

    void throwHE() {
        A.onCommand("give hegrenade");
        A.onCommand("nade_he");
        run(1.0);
        UserCmd c;
        c.fire = true;
        c.yaw = 0;
        c.pitch = 0;
        run(0.2, c);
        c.fire = false;
        step(c);
        run(0.05, c);
    }
};

static float dist3(const float *a, const float *b) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                     (a[2] - b[2]) * (a[2] - b[2]));
}

int main() {

    float P[3] = {0, 0, 0};
    float standZ = 40;
    {
        Pair p;
        p.init(false);
        standZ = p.A.player().origin[2];
        p.throwHE();
        p.run(3.0);
        bool found = false;
        for (const auto &n : p.seen) {
            if (n.boom) {
                for (int k = 0; k < 3; ++k) {
                    P[k] = n.pos[k];
                }
                found = true;
            }
        }
        check(found, "dry run: A's grenade announces where it went off");
        std::printf("     went off at (%.0f %.0f %.0f)\n", P[0], P[1], P[2]);
    }
    const float spot[3] = {P[0], P[1] + 300.f, standZ};

    {
        Pair p;
        p.init(false);
        p.B.teleportPlayer(spot[0], spot[1], spot[2], 0, 0);
        for (int i = 0; i < 50; ++i) {
            p.step(UserCmd{});
        }
        p.mirror();
        const int hp0 = p.B.health();
        p.throwHE();
        p.run(0.6);
        int throws = 0, booms = 0;
        unsigned uid = 0;
        for (const auto &n : p.seen) {
            if (!n.boom) {
                ++throws;
                uid = n.uid;
                check(n.id == cs::Id::HEGrenade && n.uid != 0 && n.age >= 0.f,
                      "throw message: HE, has a network id, age >= 0");
            } else {
                ++booms;
            }
        }
        check(throws == 1 && booms == 0, "one throw announced, no detonation yet");
        check(p.B.nadeBodies().size() == 1 && p.B.health() == hp0,
              "B flies a copy of A's grenade, unhurt so far");
        p.run(1.6);
        float bp[3] = {0, 0, 0};
        for (const auto &n : p.seen) {
            if (n.boom) {
                for (int k = 0; k < 3; ++k) {
                    bp[k] = n.pos[k];
                }
                check(n.uid == uid, "detonation names the same grenade");
            }
        }
        check(p.B.nadeBodies().empty(), "the copy is gone after the detonation message");
        const float c[3] = {p.B.player().origin[0], p.B.player().origin[1], p.B.player().origin[2]};
        const float d = dist3(bp, spot);
        const float expect = nade::kBlastDamage * (1.f - d / nade::kBlastRadius);
        const int lost = hp0 - p.B.health();
        std::printf("     B was %.0f units from the blast: lost %d hp (expected about %.0f)\n",
                    d,
                    lost,
                    expect);
        check(std::fabs(float(lost) - expect) <= 6.f && lost > 0,
              "B lost the blast's damage (once)");
        check(p.A.takeNetHits().empty(),
              "A sent no hit for B: B applies his own damage (no double damage)");
        (void)c;
    }

    {
        Pair p;
        p.init(false);
        p.B.teleportPlayer(spot[0], spot[1], spot[2], 0, 0);
        for (int i = 0; i < 50; ++i) {
            p.step(UserCmd{});
        }
        p.mirror();
        p.throwHE();
        float bp[3] = {0, 0, 0};
        float vmax = 0, away = 0;
        for (int i = 0; i < 400 && !(bp[0] != 0 || bp[1] != 0 || bp[2] != 0); ++i) {
            p.step(UserCmd{});
            for (const auto &n : p.seen) {
                if (n.boom) {
                    for (int k = 0; k < 3; ++k) {
                        bp[k] = n.pos[k];
                    }
                }
            }
        }
        for (int i = 0; i < 40; ++i) {
            p.step(UserCmd{});
            const float *v = p.B.player().velocity;
            const float s = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (s > vmax) {
                vmax = s;
                away = (v[0] * (spot[0] - bp[0]) + v[1] * (spot[1] - bp[1]));
            }
        }
        std::printf("     B's peak speed after the blast: %.0f units/s\n", vmax);
        check(vmax > 80.f, "B is knocked back by the blast");
        check(away > 0.f, "...away from the blast");
    }

    {
        Pair p;
        p.init(true);
        p.B.teleportPlayer(spot[0], spot[1], spot[2], 0, 0);
        for (int i = 0; i < 50; ++i) {
            p.step(UserCmd{});
        }
        p.mirror();
        const int hp0 = p.B.health();
        p.throwHE();
        p.run(3.0);
        float vmax = 0;
        for (int i = 0; i < 20; ++i) {
            p.step(UserCmd{});
            const float *v = p.B.player().velocity;
            vmax = std::fmax(vmax, std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]));
        }
        check(p.B.health() == hp0 && vmax < 50.f,
              "a teammate (friendly fire off) takes no damage and no knockback");
    }

    {
        Pair p;
        p.init(false);
        p.dropBoom = true;
        p.throwHE();
        p.run(1.9);
        check(p.B.nadeBodies().size() == 1, "no message: the copy is still there at its fuse time");
        p.run(2.2);
        check(p.B.nadeBodies().empty(),
              "no message: it goes off by itself once the grace period is over");
    }

    {
        Pair p;
        p.init(false);
        const int hp0 = p.B.health();
        Game::NetNade n{};
        n.boom = true;
        n.id = cs::Id::HEGrenade;
        n.uid = 12345;
        for (int k = 0; k < 3; ++k) {
            n.pos[k] = p.B.player().origin[k];
        }
        p.B.netNadeIn(p.actorAinB, n, 0.f);
        p.run(0.05);
        check(p.B.health() == hp0, "a detonation for a grenade B never saw does nothing");
        Game::NetNade t{};
        t.boom = false;
        t.id = cs::Id::AK47;
        t.uid = 777;
        t.fwd[0] = 1;
        p.B.netNadeIn(p.actorAinB, t, 0.f);
        t.id = cs::Id::HEGrenade;
        p.B.netNadeIn(9999, t, 0.f);
        check(p.B.nadeBodies().empty(),
              "a 'grenade' that is a rifle, or from an unknown player, is ignored");
    }

    {
        Game g;
        g.init("", "", true);
        g.newGame(true);
        g.botManager().setCombat(false);
        g.botManager().setWander(false);
        g.tick(UserCmd{}, 0.01f);
        const float ox = spot[0], oy = spot[1];
        bot::Bot *b = g.botManager().add(
            const_cast<PmWorld &>(g.world()),
            [&](bool, float o[3], float &y) {
                o[0] = ox;
                o[1] = oy;
                o[2] = g.player().origin[2];
                y = 180;
                return true;
            },
            false);
        check(b != nullptr, "bot added");
        for (int i = 0; i < 100; ++i) {
            g.tick(UserCmd{}, 0.01f);
        }
        const float hp0 = float(b->health);
        g.onCommand("give hegrenade");
        g.onCommand("nade_he");
        for (int i = 0; i < 100; ++i) {
            g.tick(UserCmd{}, 0.01f);
        }
        UserCmd c;
        c.fire = true;
        for (int i = 0; i < 20; ++i) {
            g.tick(c, 0.01f);
        }
        c.fire = false;
        g.tick(c, 0.01f);
        float vmax = 0;
        for (int i = 0; i < 400; ++i) {
            g.tick(UserCmd{}, 0.01f);
            vmax = std::fmax(vmax,
                             std::sqrt(b->velocity[0] * b->velocity[0] +
                                       b->velocity[1] * b->velocity[1] +
                                       b->velocity[2] * b->velocity[2]));
        }
        std::printf("     bot hp %.0f -> %d, peak speed %.0f\n", hp0, b->health, vmax);
        check(b->health < int(hp0) || !b->alive, "the bot was hurt (offline behaviour unchanged)");
        check(vmax > 80.f, "...and pushed by the blast");
    }
    std::printf("%s (%d failures)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? 1 : 0;
}
