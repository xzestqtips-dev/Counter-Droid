#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include "game/game.h"

static int g_fail = 0;

static void check(bool ok, const char *what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        ++g_fail;
    }
}

static bool overlap(const Box &a, const Box &b) {
    for (int i = 0; i < 3; ++i) {
        if (a.mx[i] <= b.mn[i] + 0.01f || a.mn[i] >= b.mx[i] - 0.01f) {
            return false;
        }
    }
    return true;
}

static Box playerBox(const Game &g) {
    const float *o = g.player().origin;
    const float h = g.player().ducking ? 18.f : 36.f;
    return Box{{o[0] - 16, o[1] - 16, o[2] - h}, {o[0] + 16, o[1] + 16, o[2] + h}};
}

int main(int argc, char **argv) {
    const std::string assets = argc > 1 ? argv[1] : "assets/cstrike/";
    const std::string mapName = argc > 2 ? argv[2] : "de_dust2";

    {
        bool ranges = true;
        for (int i = 0; i < bot::kNumSkills; ++i) {
            const bot::Skill &s = bot::skill(i);
            ranges = ranges && s.minXAimSpeed <= s.maxXAimSpeed &&
                     s.minYAimSpeed <= s.maxYAimSpeed && s.minXAimOffset <= s.maxXAimOffset &&
                     s.minYAimOffset <= s.maxYAimOffset && s.minAttackDelay <= s.maxAttackDelay &&
                     s.minSearchDelay <= s.maxSearchDelay;
        }
        check(ranges, "skill table: every min <= max");
        check(bot::skill(0).minAttackDelay < bot::skill(4).minAttackDelay &&
                  bot::skill(0).fov > bot::skill(4).fov,
              "best bot reacts faster and sees wider than the worst");
        check(bot::parseSkill("Best") == 0 && bot::parseSkill("bad") == 4 &&
                  bot::parseSkill("3") == 2 && bot::parseSkill("9") == -1 &&
                  bot::parseSkill("x") == -1,
              "parseSkill");
        check(std::string(bot::skillName(2)) == "medium", "skillName");
        check(bot::parseSkill("expert") == 5 && bot::parseSkill("mixed") == bot::kSkillMixed &&
                  bot::parseSkill("6") == 5,
              "parseSkill: expert, mixed");
        check(bot::skill(5).minAttackDelay < bot::skill(0).minAttackDelay &&
                  bot::skill(5).fov > bot::skill(0).fov &&
                  bot::skill(5).minXAimOffset < bot::skill(0).minXAimOffset,
              "expert is sharper than best");
    }

    {
        Game g;
        g.init("", "", true);
        g.botManager().setCombat(false);
        g.tick(UserCmd{}, 0.01f);
        const float px = g.player().origin[0];
        bot::Bot *b = g.botManager().add(
            const_cast<PmWorld &>(g.world()),
            [&](bool, float o[3], float &y) {
                o[0] = px + 100;
                o[1] = g.player().origin[1];
                o[2] = g.player().origin[2];
                y = 180;
                return true;
            },
            true);
        check(b != nullptr, "bot added on the box level");
        UserCmd c;
        c.forwardmove = 1;
        c.yaw = 0;
        for (int i = 0; i < 400; ++i) {
            g.tick(c, 0.01f);
        }
        const float gap = b->origin[0] - g.player().origin[0];
        std::printf("     player stopped %.1f units short of the bot (hulls touch at 32)\n", gap);
        check(gap > 31.f && gap < 36.f, "the player cannot walk through a bot");
        check(b->origin[0] - (px + 100) > 1.f, "walking into an idle bot pushes it");

        std::string who;
        g.onCommand("bot_kickall");
        check(g.botManager().count() == 0, "bot_kickall");
    }

    Game g;
    g.init(assets, mapName, false);
    if (!g.map()) {
        std::printf("FAIL map %s not loaded from %s\n", mapName.c_str(), assets.c_str());
        return 1;
    }
    g.newGame(false, 10, 1);
    g.botManager().setWander(false);
    g.botManager().setCombat(false);
    check(g.botManager().count() == 10, "newGame(bots=10) adds 10 bots");
    check(g.botManager().count(false) == 5 && g.botManager().count(true) == 5,
          "balanced: you + 4 mates vs 5 enemies (T side holds 5 bots, CT 5)");
    {
        std::set<std::string> names;
        for (const auto &b : g.bots()) {
            names.insert(b->name);
        }
        check(names.size() == 10, "names are unique");
    }
    const Box start = playerBox(g);
    int onPlayer = 0;
    for (const auto &b : g.bots()) {
        onPlayer += overlap(b->hull(), start);
    }
    check(onPlayer == 0, "nobody spawns inside the player");

    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 300; ++i) {
        g.tick(UserCmd{}, 0.01f);
    }
    double settleMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    int grounded = 0, inMap = 0, inWall = 0;
    const float *mn = g.map()->mins();
    const float *mx = g.map()->maxs();
    for (const auto &b : g.bots()) {
        grounded += b->onGround;
        inMap += b->origin[0] > mn[0] && b->origin[0] < mx[0] && b->origin[1] > mn[1] &&
                 b->origin[1] < mx[1] && b->origin[2] > mn[2] && b->origin[2] < mx[2];
        const float hmn[3] = {-16, -16, -36}, hmx[3] = {16, 16, 36};
        inWall += sweepWorld(g.world(), b->origin, b->origin, hmn, hmx).startsolid;
    }
    check(grounded == 10, "all bots standing on the floor after 3 s");
    check(inMap == 10, "all bots inside the map bounds");
    check(inWall == 0, "no bot inside geometry");
    int pairs = 0;
    for (size_t i = 0; i < g.bots().size(); ++i) {
        for (size_t j = i + 1; j < g.bots().size(); ++j) {
            pairs += overlap(g.bots()[i]->hull(), g.bots()[j]->hull());
        }
        pairs += overlap(g.bots()[i]->hull(), playerBox(g));
    }
    check(pairs == 0, "no hull overlaps another bot or the player");
    int sideOk = 0;
    for (const auto &b : g.bots()) {
        sideOk += (b->model >= 4) == b->ct;
    }
    check(sideOk == 10, "CT bots wear CT models, T bots wear T models");

    t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) {
        g.tick(UserCmd{}, 0.01f);
    }
    double idleMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("     settling: %.1f ms for 300 ticks; 10 idle bots + player: %.3f ms per tick (10 "
                "ms budget at 100 Hz)\n",
                settleMs,
                idleMs / 1000.0);
    check(idleMs / 1000.0 < 2.0, "idle bots are cheap");

    {
        const nav::Graph &nv = g.nav();
        std::printf("     nav graph: %d nodes, %d edges, built in %.0f ms\n",
                    nv.count(),
                    nv.edgeCount(),
                    nv.buildMs());
        check(nv.count() > 2000 && nv.edgeCount() > nv.count() * 3,
              "nav graph has real coverage of the map");
        int jumps = 0, drops = 0;
        for (int i = 0; i < nv.count(); ++i) {
            for (const nav::Edge &e : nv.edges(i)) {
                jumps += (e.flags & nav::kJump) != 0;
                drops += (e.flags & nav::kDrop) != 0;
            }
        }
        std::printf("     %d jump edges, %d drop edges\n", jumps, drops);
        check(jumps > 0 && drops > 0, "graph contains jump and drop links");

        float ts[3] = {-320, -1850, 128}, cs[3] = {960, 1090, 36};
        const int a = nv.nearest(ts), b = nv.nearest(cs);
        std::vector<int> path;
        check(a >= 0 && b >= 0 && nv.findPath(a, b, path) && path.size() > 20,
              "route T spawn -> CT spawn exists");
        bool chain = true;
        for (size_t i = 1; i < path.size(); ++i) {
            chain = chain && nv.edgeFlags(path[i - 1], path[i]) < 8 && [&] {
                for (const nav::Edge &e : nv.edges(path[i - 1])) {
                    if (e.to == path[i]) {
                        return true;
                    }
                }
                return false;
            }();
        }
        check(chain, "route consists of graph edges");
        float len = 0;
        for (size_t i = 1; i < path.size(); ++i) {
            len += std::hypot(nv.node(path[i]).p[0] - nv.node(path[i - 1]).p[0],
                              nv.node(path[i]).p[1] - nv.node(path[i - 1]).p[1]);
        }
        std::printf("     route length %.0f units over %zu nodes\n", len, path.size());
        auto t1 = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; ++i) {
            nv.findPath(a, b, path);
        }
        std::printf("     A* T->CT: %.2f ms\n",
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1)
                            .count() /
                        20);

        int solid = 0;
        const float hmn[3] = {-16, -16, -36}, hmx[3] = {16, 16, 36};
        for (int i = 0; i < nv.count(); ++i) {
            solid += sweepWorld(g.world(), nv.node(i).p, nv.node(i).p, hmn, hmx).startsolid;
        }
        check(solid == 0, "no nav node inside geometry");
    }
    g.botManager().setWander(true);
    {
        float startPos[10][3];
        int n = 0;
        for (const auto &b : g.bots()) {
            for (int k = 0; k < 3; ++k) {
                startPos[n][k] = b->origin[k];
            }
            ++n;
        }
        auto t1 = std::chrono::steady_clock::now();
        int inWall2 = 0, offMap = 0, ticks = 0;
        for (int sec = 0; sec < 60; ++sec) {
            for (int i = 0; i < 100; ++i) {
                g.tick(UserCmd{}, 0.01f);
                ++ticks;
            }
            for (const auto &b : g.bots()) {
                const float hh = b->ducking ? 18.f : 36.f, hmn[3] = {-16, -16, -hh},
                            hmx[3] = {16, 16, hh};
                inWall2 += sweepWorld(g.world(), b->origin, b->origin, hmn, hmx).startsolid;
                offMap +=
                    !(b->origin[0] > mn[0] && b->origin[0] < mx[0] && b->origin[1] > mn[1] &&
                      b->origin[1] < mx[1] && b->origin[2] > mn[2] - 100 && b->origin[2] < mx[2]);
            }
        }
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1)
                .count();
        std::printf("     60 s of 10 wandering bots: %.3f ms per tick\n", ms / ticks);
        float far = 0, minTravel = 1e30f;
        int goals = 0, stuck = 0, moved = 0, n2 = 0;
        for (const auto &b : g.bots()) {
            const float d =
                std::hypot(b->origin[0] - startPos[n2][0], b->origin[1] - startPos[n2][1]);
            far += d;
            minTravel = std::min(minTravel, d);
            ++n2;
            goals += b->goalsReached;
            stuck += b->stuckEvents;
            moved += d > 300.f;
        }
        std::printf("     avg displacement %.0f, min %.0f, goals reached %d, stuck events %d\n",
                    far / 10,
                    minTravel,
                    goals,
                    stuck);
        check(moved >= 9, "bots walk away from their spawn (>= 9 of 10 travelled 300+ units)");
        check(goals >= 10, "bots reach their goals and pick new ones");
        check(inWall2 == 0, "wandering bots never end up inside geometry");
        check(offMap == 0, "wandering bots stay inside the map");
        check(stuck <= 10, "stuck recovery is rare");
        check(ms / ticks < 2.0, "10 wandering bots fit the tick budget");
    }
    g.botManager().setWander(false);

    {
        Game c;
        c.init(assets, mapName, false);
        c.newGame(false, 0, 0);
        c.botManager().setCombat(false);
        c.botManager().setWander(false);
        bot::Bot *v = c.addBot(true, 4);
        bot::Bot *mate = c.addBot(false, 4);
        for (int i = 0; i < 50; ++i) {
            c.tick(UserCmd{}, 0.01f);
        }
        const int money0 = c.money();
        check(c.damage(0, v->id, 30, 1, cs::Id::AK47) && !v->alive,
              "headshot (x4) kills a 100 hp bot with one AK-47 bullet");
        check(c.kills() == 1 && c.money() == money0 + 300,
              "kill credited to the player: +$300 AK-47 reward");
        check(!c.killFeed().empty() &&
                  c.killFeed().back().text.find("headshot") != std::string::npos,
              "kill feed names the headshot");
        for (int i = 0; i < 350; ++i) {
            c.tick(UserCmd{}, 0.01f);
        }
        check(v->alive && v->health == 100, "bot respawns after 3 s with full health");
        check(!c.damage(0, mate->id, 50, 2, cs::Id::AK47) && mate->health == 100,
              "friendly fire is off");
        v->eco.setArmor(100, true);
        const int before = v->health;
        c.damage(0, v->id, 30, 2, cs::Id::AK47);
        check(before - v->health >= 22 && before - v->health <= 25 && v->eco.armor() < 100,
              "armor: AK-47 chest hit does 30 * 0.775 to health and wears the vest");
        v->eco.setArmor(0, false);
        const int h1 = v->health;
        c.damage(0, v->id, 40, 6, cs::Id::AK47);
        check(h1 - v->health == 30, "leg hit does x0.75");
        check(!c.damage(v->id, 0, 40, 2, cs::Id::AK47) && c.health() == 60,
              "a bot's bullet hurts the player (100 -> 60)");
        check(c.damage(v->id, 0, 100, 2, cs::Id::AK47) && c.dead() && c.deaths() == 1,
              "the player can die");
        for (int i = 0; i < 350; ++i) {
            c.tick(UserCmd{}, 0.01f);
        }
        check(!c.dead() && c.health() == 100, "the player respawns after 3 s");
        v->eco.setMoney(5000);
        v->buyGear();
        check(v->arsenal.inSlot(cs::Slot::Primary) == cs::Id::M4A1 && v->eco.armor() > 0,
              "CT bot with $5000 buys an M4A1 and armor");
        v->eco.setMoney(0);
        v->eco.setArmor(0, false);
        v->buyGear();
        check(v->arsenal.inSlot(cs::Slot::Primary) == cs::Id::None && v->arsenal.owns(cs::Id::USP),
              "broke bot keeps knife + USP only");
    }

    {
        Game c;
        c.init(assets, mapName, false);
        c.newGame(false, 0, 0);
        bot::Bot *a = c.addBot(false, 0);
        bot::Bot *b = c.addBot(true, 0);
        const nav::Graph &nv = c.nav();
        uint32_t r = 12345;
        int na = -1, nb = -1;
        for (int tries = 0; tries < 20000 && na < 0; ++tries) {
            r = r * 1664525u + 1013904223u;
            const int i = int(r >> 8) % nv.count();
            r = r * 1664525u + 1013904223u;
            const int j = int(r >> 8) % nv.count();
            const float *p = nv.node(i).p;
            const float *q = nv.node(j).p;
            const float d = std::hypot(p[0] - q[0], p[1] - q[1]);
            if (d < 400 || d > 800 || std::fabs(p[2] - q[2]) > 20) {
                continue;
            }
            const float e1[3] = {p[0], p[1], p[2] + 17}, e2[3] = {q[0], q[1], q[2] + 17},
                        z[3] = {0, 0, 0};
            if (sweepWorld(c.world(), e1, e2, z, z).hit) {
                continue;
            }
            na = i;
            nb = j;
        }
        check(na >= 0, "found two nav points in line of sight, 400-800 units apart");
        const float *pa = nv.node(na).p;
        const float *pb = nv.node(nb).p;
        a->spawn(pa, std::atan2(pb[1] - pa[1], pb[0] - pa[0]) * 57.29578f);
        b->spawn(pb, std::atan2(pa[1] - pb[1], pa[0] - pb[0]) * 57.29578f);
        c.teleportPlayer(5000, 5000, 5000, 0, 0);
        int ticks = 0;
        while (ticks < 2500 &&
               c.botManager().byId(a->id)->deaths + c.botManager().byId(b->id)->deaths == 0) {
            c.tick(UserCmd{}, 0.01f);
            ++ticks;
        }
        std::printf("     duel: first death after %.2f s; shots fired %d / %d\n",
                    ticks * 0.01,
                    a->shotsFired,
                    b->shotsFired);
        check(a->deaths + b->deaths >= 1,
              "two best-skill bots in sight of each other: one kills the other within 25 s");
        check(a->shotsFired + b->shotsFired > 0, "the duel used real weapon shots");
        check(a->kills + b->kills >= 1, "the kill is credited to the shooter");
    }

    {
        Game c;
        c.init(assets, mapName, false);
        c.newGame(false, 0, 0);
        c.botManager().setWander(false);
        c.botManager().setCombat(false);
        bot::Bot *e = c.addBot(true, 0);
        const nav::Graph &nv = c.nav();
        uint32_t r = 777;
        int na = -1, nb = -1;
        for (int tries = 0; tries < 20000 && na < 0; ++tries) {
            r = r * 1664525u + 1013904223u;
            const int i = int(r >> 8) % nv.count();
            r = r * 1664525u + 1013904223u;
            const int j = int(r >> 8) % nv.count();
            const float *p = nv.node(i).p;
            const float *q = nv.node(j).p;
            const float d = std::hypot(p[0] - q[0], p[1] - q[1]);
            if (d < 300 || d > 600 || std::fabs(p[2] - q[2]) > 20) {
                continue;
            }
            const float e1[3] = {p[0], p[1], p[2] + 17}, e2[3] = {q[0], q[1], q[2] + 17},
                        z[3] = {0, 0, 0};
            if (sweepWorld(c.world(), e1, e2, z, z).hit) {
                continue;
            }
            na = i;
            nb = j;
        }
        const float *pa = nv.node(na).p;
        const float *pb = nv.node(nb).p;
        e->spawn(pb, 0);
        c.teleportPlayer(pa[0], pa[1], pa[2], 0, 0);
        c.arsenal().give(cs::Id::AK47);
        c.arsenal().select(cs::Id::AK47);
        for (int i = 0; i < 100; ++i) {
            c.tick(UserCmd{}, 0.01f);
        }
        int t = 0;
        for (; t < 800 && e->alive; ++t) {
            const float *o = c.player().origin;
            const float dx = e->origin[0] - o[0], dy = e->origin[1] - o[1],
                        dz = (e->origin[2] + 8) - (o[2] + c.viewHeight());
            UserCmd u;
            u.yaw = std::atan2(dy, dx) * 57.29578f;
            u.pitch = -std::atan2(dz, std::hypot(dx, dy)) * 57.29578f;
            u.fire = true;
            c.tick(u, 0.01f);
        }
        std::printf("     player vs idle bot: killed after %.2f s\n", t * 0.01);
        check(!e->alive && c.kills() >= 1, "the player's own bullets hit and kill a bot");

        c.botManager().setCombat(true);
        for (int i = 0; i < 400; ++i) {
            c.tick(UserCmd{}, 0.01f);
        }
        e->spawn(pb, std::atan2(pa[1] - pb[1], pa[0] - pb[0]) * 57.29578f);
        c.teleportPlayer(pa[0], pa[1], pa[2], 0, 0);
        int t2 = 0;
        while (t2 < 1500 && !c.dead()) {
            UserCmd u;
            u.yaw = 0;
            c.tick(u, 0.01f);
            ++t2;
        }
        std::printf("     idle player vs bot: dead after %.2f s\n", t2 * 0.01);
        check(c.dead(), "a best-skill bot kills the idle player");
    }

    {
        Game c;
        c.init(assets, mapName, false);
        c.newGame(false, 0, 0);
        c.ensureNav();
        const nav::Graph &nv = c.nav();
        uint32_t r = 4242;
        int na = -1, nb = -1;
        for (int tries = 0; tries < 20000 && na < 0; ++tries) {
            r = r * 1664525u + 1013904223u;
            const int i = int(r >> 8) % nv.count();
            r = r * 1664525u + 1013904223u;
            const int j = int(r >> 8) % nv.count();
            const float *p = nv.node(i).p;
            const float *q = nv.node(j).p;
            const float d = std::hypot(p[0] - q[0], p[1] - q[1]);
            if (d < 300 || d > 600 || std::fabs(p[2] - q[2]) > 20) {
                continue;
            }
            const float e1[3] = {p[0], p[1], p[2] + 17}, e2[3] = {q[0], q[1], q[2] + 17},
                        z[3] = {0, 0, 0};
            if (sweepWorld(c.world(), e1, e2, z, z).hit) {
                continue;
            }
            na = i;
            nb = j;
        }
        const float *pa = nv.node(na).p;
        const float *pb = nv.node(nb).p;
        std::vector<Target> ts;
        ts.push_back({{pb[0], pb[1], pb[2]}, 0.f, true});
        c.setTargets(ts);
        c.teleportPlayer(pa[0], pa[1], pa[2], 0, 0);
        c.arsenal().give(cs::Id::AK47);
        c.arsenal().select(cs::Id::AK47);
        for (int i = 0; i < 100; ++i) {
            c.tick(UserCmd{}, 0.01f);
        }
        const int money0 = c.money();
        int t = 0;
        for (; t < 400 && c.targets()[0].health > 0; ++t) {
            const float *o = c.player().origin;
            const float dx = pb[0] - o[0], dy = pb[1] - o[1],
                        dz = (pb[2] + 8) - (o[2] + c.viewHeight());
            UserCmd u;
            u.yaw = std::atan2(dy, dx) * 57.29578f;
            u.pitch = -std::atan2(dz, std::hypot(dx, dy)) * 57.29578f;
            u.fire = true;
            c.tick(u, 0.01f);
        }
        check(c.targets()[0].health <= 0 && c.money() == money0 + 500,
              "player bullets kill a stand-in dummy (+$500)");

        c.setTargets({});
        c.botManager().setWander(false);
        c.botManager().setCombat(false);
        bot::Bot *e = c.addBot(true, 4);
        const float dx = pb[0] - pa[0], dy = pb[1] - pa[1], dl = std::hypot(dx, dy),
                    yawTo = std::atan2(dy, dx) * 57.29578f;
        const float bp[3] = {pa[0] + dx / dl * 28.f, pa[1] + dy / dl * 28.f, pa[2]};
        e->spawn(bp, yawTo);
        c.arsenal().select(cs::Id::Knife);
        for (int i = 0; i < 100; ++i) {
            c.tick(UserCmd{}, 0.01f);
        }
        const int hp0 = e->health;
        for (int i = 0; i < 200 && e->alive; ++i) {
            UserCmd u;
            u.yaw = yawTo;
            u.pitch = 0;
            u.fire = true;
            c.tick(u, 0.01f);
        }
        std::printf("     knife on a bot from behind: %d -> %d hp\n", hp0, e->health);
        check(e->health < hp0, "the player's knife hurts a bot");
    }

    {
        Game c;
        c.init(assets, mapName, false);
        c.newGame(false, 24, 1);
        auto t1 = std::chrono::steady_clock::now();
        int inWall3 = 0;
        for (int sec = 0; sec < 60; ++sec) {
            for (int i = 0; i < 100; ++i) {
                c.tick(UserCmd{}, 0.01f);
            }
            for (const auto &b : c.bots()) {
                if (b->alive) {
                    const float hh = b->ducking ? 18.f : 36.f, hmn[3] = {-16, -16, -hh},
                                hmx[3] = {16, 16, hh};
                    inWall3 += sweepWorld(c.world(), b->origin, b->origin, hmn, hmx).startsolid;
                }
            }
        }
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1)
                .count() /
            6000.0;
        int kills = 0, deaths = 0, alive = 0, armed = 0, shots = 0;
        for (const auto &b : c.bots()) {
            kills += b->kills;
            deaths += b->deaths;
            alive += b->alive;
            armed += b->arsenal.current() != cs::Id::Knife;
            shots += b->shotsFired;
        }
        std::printf("     24-bot melee, 60 s: %d kills, %d bot deaths, %d shots, %.3f ms per tick, "
                    "player kills %d / deaths %d\n",
                    kills,
                    deaths,
                    shots,
                    ms,
                    c.kills(),
                    c.deaths());
        check(kills >= 5 && shots > 30, "24 bots fight: kills happen and shots are fired");
        check(kills + c.kills() >= deaths, "every death has a killer");
        check(alive >= 20, "dead bots respawn (>= 20 of 24 alive at the end)");
        check(armed >= 20, "bots hold a gun, not the knife");
        check(inWall3 == 0, "nobody inside geometry during the fight");
        check(ms < 4.0, "24-bot melee fits the tick budget");
    }

    g.botManager().setCombat(false);
    g.onCommand("bot_kickall");
    check(g.bots().empty(), "bot_kickall empties the server");
    for (int i = 0; i < 40; ++i) {
        g.onCommand("bot_add ct best");
    }
    check(int(g.bots().size()) == bot::kMaxBots, "bot_add stops at kMaxBots");
    pairs = 0;
    int ctCount = 0, wall2 = 0;
    for (size_t i = 0; i < g.bots().size(); ++i) {
        ctCount += g.bots()[i]->ct;
        for (size_t j = i + 1; j < g.bots().size(); ++j) {
            pairs += overlap(g.bots()[i]->hull(), g.bots()[j]->hull());
        }
        const float hmn[3] = {-16, -16, -36}, hmx[3] = {16, 16, 36};
        wall2 +=
            sweepWorld(g.world(), g.bots()[i]->origin, g.bots()[i]->origin, hmn, hmx).startsolid;
    }
    check(pairs == 0 && wall2 == 0,
          "24 bots on 3 base spawns: all on free spots, none overlapping");
    check(ctCount == bot::kMaxBots && g.bots()[0]->skill == 0, "bot_add ct best: side and skill");
    g.onCommand("bot_skill worse");
    check(g.bots()[5]->skill == 3, "bot_skill sets every bot");
    std::string first = g.bots()[0]->name;
    g.onCommand("bot_kick " + first);
    check(int(g.bots().size()) == bot::kMaxBots - 1 && !g.botManager().byName(first),
          "bot_kick <name>");
    g.onCommand("bot_kick");
    check(int(g.bots().size()) == bot::kMaxBots - 2, "bot_kick removes the last bot");
    for (int i = 0; i < 100; ++i) {
        g.tick(UserCmd{}, 0.01f);
    }
    g.onCommand("respawn");
    {
        int on = 0;
        for (const auto &b : g.bots()) {
            on += overlap(b->hull(), playerBox(g));
        }
        check(on == 0, "player respawn avoids bots");
    }

    std::printf("\n%s\n", g_fail ? "SOME CHECKS FAILED" : "all checks passed");
    return g_fail ? 1 : 0;
}
