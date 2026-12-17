#include <cmath>
#include <cstdio>
#include <string>
#include "game/game.h"

static int g_fail = 0;

static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        ++g_fail;
    }
}

static void run(Game& g, float sec, const UserCmd& c = UserCmd{}) {
    for (int i = 0, n = int(sec * 100.f); i < n; ++i) {
        g.tick(c, 0.01f);
    }
}

static void killSide(Game& g, bool ct) {
    for (const auto& b : g.bots()) {
        if (b->ct == ct && b->alive) {
            g.damage(kActorPlayer, b->id, 500.f, 2, cs::Id::AK47);
        }
    }
}

static bool contains(const std::string& s, const char* w) {
    return s.find(w) != std::string::npos;
}

int main(int argc, char** argv) {
    const std::string assets = argc > 1 ? argv[1] : "assets/cstrike/";
    const std::string mapName = argc > 2 ? argv[2] : "de_dust2";

    gm::Config cl;
    cl.mode = gm::Mode::Classic;
    cl.perTeam = 5;
    cl.freezeTime = 3.f;
    cl.roundTime = 30.f;
    cl.endDelay = 2.f;
    cl.matchEndDelay = 3.f;
    cl.winRounds = 2;
    {
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(cl, false, 1);
        check(g.modeActive() && !g.freeForAll(), "Classic is on, teams matter");
        check(g.bots().size() == 9 && g.botManager().count(false) == 4 &&
                  g.botManager().count(true) == 5,
              "5v5: you + 4 mates (T) vs 5 enemies (CT)");
        check(g.aliveCount(false) == 5 && g.aliveCount(true) == 5, "everybody alive at the start");
        check(g.phase() == gm::Phase::Freeze && g.roundNumber() == 1, "round 1 starts frozen");
        const float p0[3] = {g.player().origin[0], g.player().origin[1], g.player().origin[2]};
        const float b0[3] = {g.bots()[0]->origin[0], g.bots()[0]->origin[1],
                             g.bots()[0]->origin[2]};
        UserCmd fwd;
        fwd.forwardmove = 250.f;
        fwd.fire = true;
        run(g, 2.f, fwd);
        check(std::fabs(g.player().origin[0] - p0[0]) < 1.f &&
                  std::fabs(g.player().origin[1] - p0[1]) < 1.f,
              "you cannot move during the freeze time");
        check(std::fabs(g.bots()[0]->origin[0] - b0[0]) < 1.f &&
                  std::fabs(g.bots()[0]->origin[1] - b0[1]) < 1.f,
              "bots hold still during the freeze time");
        run(g, 1.5f);
        check(g.phase() == gm::Phase::Live, "freeze ends, the round goes live");
        run(g, 3.f, fwd);
        check(std::hypot(g.player().origin[0] - p0[0], g.player().origin[1] - p0[1]) > 20.f,
              "you can move once it is live");

        killSide(g, true);
        run(g, 0.05f);
        check(g.phase() == gm::Phase::RoundEnd && g.teamWins(false) == 1 && g.teamWins(true) == 0,
              "CT wiped: T win the round");
        check(contains(g.banner(), "Terrorists Win!"), "banner announces the winner");
        run(g, 2.2f);
        check(g.phase() == gm::Phase::Freeze && g.roundNumber() == 2, "next round starts");
        check(g.aliveCount(false) == 5 && g.aliveCount(true) == 5, "the dead are back for round 2");
        bool full = true;
        for (const auto& b : g.bots()) {
            full = full && b->health == 100;
        }
        check(full && g.health() == 100, "everybody at full health");

        run(g, 3.5f);
        for (const auto& b : g.bots()) {
            if (b->ct) {
                g.damage(b->id, kActorPlayer, 500.f, 2, cs::Id::AK47);
                break;
            }
        }
        check(g.dead(), "you can die");
        run(g, 5.f);
        check(g.dead() && g.phase() == gm::Phase::Live,
              "dead players do not respawn in the middle of a round");
        killSide(g, true);
        run(g, 0.05f);
        check(g.phase() == gm::Phase::MatchEnd,
              "the round ends when your mates win it while you are dead (it was win number 2: "
              "match over)");
        check(g.teamWins(false) == 2 && contains(g.banner(), "win the match"),
              "second win takes the match (winRounds 2)");
        check(g.phase() == gm::Phase::MatchEnd || g.phase() == gm::Phase::RoundEnd, "match over");
        run(g, 3.2f);
        check(g.roundNumber() == 1 && g.teamWins(false) == 0 && !g.dead() &&
                  g.phase() == gm::Phase::Freeze,
              "a new match starts after the match-end delay");
    }
    {
        gm::Config c = cl;
        c.roundTime = 2.f;
        c.winRounds = 5;
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(c, false, 4);
        run(g, 3.2f);
        run(g, 2.2f);
        check(g.teamWins(true) == 1 || g.phase() == gm::Phase::RoundEnd || g.roundNumber() >= 2,
              "time up ends the round");
    }
    {
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(cl, true, 1);
        run(g, 3.5f);
        for (const auto& b : g.bots()) {
            if (!b->ct) {
                g.damage(kActorPlayer, b->id, 500.f, 2, cs::Id::M4A1);
            }
        }
        run(g, 0.05f);
        check(g.teamWins(true) == 1 && contains(g.banner(), "Counter-Terrorists Win!"),
              "CT player: CT win the round");
    }
    {
        gm::Config c = cl;
        c.perTeam = 1;
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(c, true, 1);
        check(g.bots().size() == 1 && g.botManager().count(false) == 1, "1v1: one enemy bot");
        c.perTeam = 99;
        Game h;
        h.init(assets, mapName, false);
        h.startMatch(c, true, 1);
        check(int(h.bots().size()) == 23, "team size is clamped to 12v12 (23 bots)");
    }
    {
        gm::Config c = cl;
        c.perTeam = 3;
        c.winRounds = 99;
        c.roundTime = 40.f;
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(c, false, 0);
        UserCmd idle;
        run(g, 90.f, idle);
        check(g.roundNumber() >= 2, "rounds advance on their own with bots fighting");
        int k = 0;
        for (const auto& b : g.bots()) {
            k += b->kills;
        }
        check(k > 0, "bots kill each other across the teams");
    }

    gm::Config dm;
    dm.mode = gm::Mode::Deathmatch;
    dm.dmPlayers = 6;
    dm.fragLimit = 3;
    dm.timeLimit = 60.f;
    dm.matchEndDelay = 3.f;
    {
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(dm, true, 1);
        check(g.modeActive() && g.freeForAll(), "Deathmatch is on: free for all");
        check(g.bots().size() == 5 && g.phase() == gm::Phase::Live,
              "6 players: you + 5 bots, live straight away");

        const bot::Bot* a = nullptr;
        const bot::Bot* b = nullptr;
        for (const auto& x : g.bots()) {
            for (const auto& y : g.bots()) {
                if (x.get() != y.get() && x->ct == y->ct && !a) {
                    a = x.get();
                    b = y.get();
                }
            }
        }
        check(a && g.damage(a->id, b->id, 10.f, 2, cs::Id::AK47) == false && b->health < 100,
              "a bot damages a bot wearing the same model (no teams)");
        bot::Bot* mate = nullptr;
        for (const auto& x : g.bots()) {
            if (x->ct == g.isCT()) {
                mate = x.get();
                break;
            }
        }
        check(mate && g.damage(kActorPlayer, mate->id, 500.f, 2, cs::Id::AK47) && !mate->alive,
              "you can kill a bot of your own side");
        check(g.kills() == 1, "that counts as a frag");
        run(g, 3.2f);
        check(mate->alive && mate->health == 100, "dead bots respawn after the delay");
        g.damage(g.bots()[2]->id, kActorPlayer, 500.f, 2, cs::Id::AK47);
        check(g.dead(), "you die");
        run(g, 3.2f);
        check(!g.dead() && g.health() == 100, "and respawn after the delay");
        const int fr = g.kills();
        for (const auto& x : g.bots()) {
            if (g.kills() >= dm.fragLimit) {
                break;
            }
            if (x->alive) {
                g.damage(kActorPlayer, x->id, 500.f, 2, cs::Id::AK47);
            }
        }
        run(g, 0.05f);
        check(g.kills() > fr && g.phase() == gm::Phase::MatchEnd && contains(g.banner(), "You win"),
              "reaching the frag limit wins the match");
        run(g, 3.2f);
        check(g.phase() == gm::Phase::Live && g.kills() == 0 && !contains(g.banner(), "win"),
              "the next match starts");
    }
    {
        gm::Config c = dm;
        c.dmPlayers = 9;
        c.fragLimit = 1000;
        c.timeLimit = 500.f;
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(c, false, 0);
        run(g, 120.f);
        int k = 0, d = 0;
        for (const auto& b : g.bots()) {
            k += b->kills;
            d += b->deaths;
        }
        check(k > 20, "bots score frags against each other");
        int alive = 0;
        for (const auto& b : g.bots()) {
            alive += b->alive;
        }
        check(d > int(g.bots().size()) && alive >= 1,
              "dead bots keep coming back (some died more than once)");
        const auto st = g.standings();
        bool sorted = true;
        for (size_t i = 1; i < st.size(); ++i) {
            sorted = sorted && st[i - 1].kills >= st[i].kills;
        }
        check(st.size() == 9 && sorted, "standings: everybody, best first");
    }
    {
        gm::Config c = dm;
        c.fragLimit = 1000;
        c.timeLimit = 2.f;
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(c, true, 4);
        run(g, 2.3f);
        check(g.phase() == gm::Phase::MatchEnd, "time limit ends the match");
    }

    gm::Config tdm;
    tdm.mode = gm::Mode::TeamDeathmatch;
    tdm.perTeam = 3;
    tdm.fragLimit = 3;
    tdm.timeLimit = 60.f;
    tdm.matchEndDelay = 3.f;
    {
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(tdm, true, 1);
        check(g.modeActive() && !g.freeForAll() && !g.roundBased(), "TDM: teams matter, no rounds");
        check(g.bots().size() == 5 && g.botManager().count(false) == 3 &&
                  g.botManager().count(true) == 2,
              "TDM 3v3: you + 2 mates vs 3 enemies");
        check(g.phase() == gm::Phase::Live && g.teamWins(true) == 0 && g.teamWins(false) == 0,
              "TDM is live straight away at 0 - 0");
        bot::Bot* foe = nullptr;
        for (const auto& x : g.bots()) {
            if (!x->ct) {
                foe = x.get();
                break;
            }
        }
        check(foe && g.damage(kActorPlayer, foe->id, 500.f, 2, cs::Id::AK47) && !foe->alive,
              "TDM: you can kill an enemy");
        run(g, 0.05f);
        check(g.teamWins(true) == 1, "TDM: the kill scores for your team");
        run(g, 3.2f);
        check(foe->alive && foe->health == 100,
              "TDM: the dead respawn after the delay (no rounds)");
        killSide(g, false);
        run(g, 0.05f);
        check(g.phase() == gm::Phase::MatchEnd && contains(g.banner(), "Counter-Terrorists win"),
              "TDM: the team that reaches the frag limit wins");
        run(g, 3.2f);
        check(g.phase() == gm::Phase::Live && g.teamWins(true) == 0 && g.kills() == 0,
              "TDM: the next match starts at 0 - 0");
    }
    {
        gm::Config c = tdm;
        c.fragLimit = 1000;
        c.timeLimit = 2.f;
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(c, false, 4);
        run(g, 2.3f);
        check(g.phase() == gm::Phase::MatchEnd, "TDM: time limit ends the match");
    }

    gm::Config lms;
    lms.mode = gm::Mode::LastManStanding;
    lms.dmPlayers = 4;
    lms.freezeTime = 2.f;
    lms.roundTime = 60.f;
    lms.matchEndDelay = 3.f;
    {
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(lms, true, 1);
        check(g.modeActive() && g.freeForAll() && g.roundBased(), "LMS: free for all, round based");
        check(g.bots().size() == 3 && g.phase() == gm::Phase::Freeze && g.lmsAlive() == 4,
              "LMS: 4 players start in a freeze");
        run(g, 2.3f);
        check(g.phase() == gm::Phase::Live, "LMS: live after the freeze");
        bot::Bot* a = g.bots()[0].get();
        check(g.damage(kActorPlayer, a->id, 500.f, 2, cs::Id::AK47) && !a->alive,
              "LMS: you can eliminate a bot");
        run(g, 0.05f);
        check(g.phaseTimeLeft() <= gm::kLmsBase + gm::kLmsPerAlive * 3.f + 0.2f,
              "LMS: an elimination shrinks the clock");
        run(g, 6.f);
        check(!a->alive && g.lmsAlive() == 3, "LMS: nobody respawns");
        for (size_t i = 1; i < g.bots().size(); ++i) {
            if (g.bots()[i]->alive) {
                g.damage(kActorPlayer, g.bots()[i]->id, 500.f, 2, cs::Id::AK47);
            }
        }
        run(g, 0.05f);
        check(g.phase() == gm::Phase::MatchEnd && contains(g.banner(), "last one standing"),
              "LMS: the last one alive wins the match");
        run(g, 3.2f);
        check(g.phase() == gm::Phase::Freeze && g.lmsAlive() == 4 && !g.dead(),
              "LMS: a new match starts with everybody back");
    }
    {
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(lms, true, 1);
        run(g, 2.3f);
        g.damage(g.bots()[0]->id, kActorPlayer, 500.f, 2, cs::Id::AK47);
        run(g, 6.f);
        check(g.dead() && g.phase() != gm::Phase::MatchEnd,
              "LMS: you stay dead, the match goes on without you");
    }
    {
        gm::Config c = lms;
        c.freezeTime = 0.5f;
        c.roundTime = 3.f;
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(c, true, 4);
        run(g, 4.5f);
        check(g.phase() == gm::Phase::MatchEnd && contains(g.banner(), "win"),
              "LMS: time up ends the match with a winner");
    }

    gm::Config vip;
    vip.mode = gm::Mode::Vip;
    vip.perTeam = 3;
    vip.freezeTime = 2.f;
    vip.roundTime = 20.f;
    vip.endDelay = 2.f;
    vip.matchEndDelay = 3.f;
    vip.winRounds = 2;
    {
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(vip, false, 1);
        check(g.vipMode() && g.roundBased() && !g.freeForAll(), "VIP: teams, rounds");
        const bot::Bot* v = g.botManager().byId(g.vipId());
        check(v && v->ct && g.vipId() > 0 && !g.youAreVip(),
              "VIP: a CT bot is the VIP when you are a T");
        check(v && v->arsenal.inSlot(cs::Slot::Primary) == cs::Id::None && v->eco.armor() == 100,
              "VIP: pistol only, full armor");
        run(g, 2.3f);
        check(g.phase() == gm::Phase::Live, "VIP: live after the freeze");
        check(g.damage(kActorPlayer, g.vipId(), 500.f, 2, cs::Id::AK47),
              "VIP: you can kill the VIP");
        run(g, 0.1f);
        check(g.phase() == gm::Phase::RoundEnd && g.teamWins(false) == 1 &&
                  contains(g.banner(), "Terrorists Win!"),
              "VIP: killing the VIP wins the round for the Ts");
        run(g, 2.3f);
        check(g.phase() == gm::Phase::Freeze && g.roundNumber() == 2 && g.vipId() >= 0 &&
                  g.botManager().byId(g.vipId())->alive,
              "VIP: the next round has a (living) VIP again");
    }
    {
        Game g;
        g.init(assets, mapName, true);
        g.startMatch(vip, true, 1);
        run(g, 2.3f);
        killSide(g, false);
        run(g, 0.1f);
        check(g.phase() != gm::Phase::Live && g.teamWins(true) == 1, "VIP: every T dead = CT win");
    }
    {
        gm::Config c = vip;
        c.roundTime = 2.f;
        c.freezeTime = 0.5f;
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(c, true, 4);
        run(g, 3.2f);
        check(g.teamWins(true) + g.teamWins(false) >= 1,
              "VIP: the round is decided when the time is up");
    }
    {
        Game g;
        g.init(assets, mapName, false);
        g.startMatch(dm, true, 1);
        g.newGame(true, 4, 1);
        check(!g.modeActive() && !g.freeForAll() && g.bots().size() == 4,
              "newGame = old practice setup, modes off");
    }
    {
        // bombsites: floor centre of each, found through the nav graph
        gm::Config c = cl;
        c.roundTime = 115.f;
        c.freezeTime = 0.f;
        c.winRounds = 16;
        c.maxRounds = 30;
        using BS = Game::BombState;
        float spot[2][3] = {};
        {
            Game g;
            g.init(assets, mapName, false);
            g.startMatch(c, false, 1);
            check(g.bombMode(), "bomb: Classic on a map with sites");
            check(g.bomb().state == BS::Carried, "bomb: a Terrorist carries it");
            for (int i = 0; i < 2; ++i) {
                const auto& v = g.map()->bombSites()[size_t(i)];
                const float mid[3] = {(v.mn[0] + v.mx[0]) * .5f, (v.mn[1] + v.mx[1]) * .5f, 100.f};
                const int n = g.nav().nearest(mid, 600.f);
                check(n >= 0 && g.bombSiteAt(g.nav().node(n).p) == i,
                      "bomb: the site has walkable floor in it");
                if (n >= 0) {
                    for (int k = 0; k < 3; ++k) {
                        spot[i][k] = g.nav().node(n).p[k];
                    }
                    std::printf("site %d floor %.0f %.0f %.0f\n", i, spot[i][0], spot[i][1],
                                spot[i][2]);
                }
            }
        }
        // bots only: you are dead, they play it out
        int planted = 0, exploded = 0, defused = 0;
        {
            Game g;
            g.init(assets, mapName, false);
            g.startMatch(c, false, 2);
            g.hurt(1000, false);
            BS last = BS::None;
            for (int i = 0; i < 100 * 900 && g.phase() != gm::Phase::MatchEnd; ++i) {
                g.tick(UserCmd{}, 0.01f);
                const BS now = g.bomb().state;
                if (now != last) {
                    planted += now == BS::Planted;
                    exploded += now == BS::Exploded;
                    defused += now == BS::Defused;
                    last = now;
                }
                if (!g.dead()) {
                    g.hurt(1000, false);
                }
            }
            std::printf("bots: %d rounds, planted %d, exploded %d, defused %d\n", g.roundNumber(),
                        planted, exploded, defused);
        }
        check(planted > 0, "bomb: bots plant it");
        // you plant and defuse
        for (int ct = 0; ct < 2; ++ct) {
            Game g;
            g.init(assets, mapName, false);
            g.startMatch(c, false, 1);
            for (int tries = 0; tries < 60 && !g.youCarryBomb(); ++tries) {
                g.startMatch(c, false, 1);
            }
            run(g, 0.1f);
            g.teleportPlayer(spot[0][0], spot[0][1], spot[0][2] + 40.f, 0.f, 0.f);
            run(g, 1.f);
            UserCmd use, plant;
            use.attack2 = true; // scope defuses
            plant.fire = true;
            run(g, 2.f, plant);
            check(g.youCarryBomb() && g.bombProgress() > 0.5f, "bomb: planting takes time");
            run(g, 1.2f, plant);
            check(g.bomb().state == BS::Planted, "bomb: you plant it");
            if (!ct) {
                // somewhere no bot can reach, so nobody defuses it
                const float sky[3] = {spot[0][0], spot[0][1], spot[0][2] + 3000.f};
                g.forcePlant(sky);
                run(g, 44.f);
                check(g.bomb().state == BS::Planted && g.phase() == gm::Phase::Live,
                      "bomb: round goes on while it ticks");
                run(g, 1.5f);
                check(g.bomb().state == BS::Exploded && g.teamWins(false) == 1 &&
                          contains(g.banner(), "Target Successfully Bombed!"),
                      "bomb: it explodes and the Ts win");
                for (int i = 0; i < 2; ++i) {
                    Game e;
                    e.init(assets, mapName, false);
                    e.startMatch(c, true, 1);
                    run(e, 0.1f);
                    e.forcePlant(spot[i]);
                    killSide(e, false);
                    bool done = false;
                    for (int k = 0; k < 440 && !done; ++k) {
                        run(e, 0.1f);
                        done = e.bomb().state == BS::Defused;
                    }
                    check(done, "bomb: CT bots go and defuse it");
                }
            } else {
                Game d;
                d.init(assets, mapName, false);
                d.startMatch(c, true, 1);
                run(d, 0.1f);
                d.forcePlant(spot[1]);
                killSide(d, false);
                d.teleportPlayer(spot[1][0], spot[1][1], spot[1][2] + 40.f, 0.f, 0.f);
                run(d, 0.5f);
                run(d, 9.f, use);
                check(d.bomb().state == BS::Planted, "bomb: defusing without a kit takes 10 s");
                run(d, 1.5f, use);
                check(d.bomb().state == BS::Defused && d.teamWins(true) == 1 &&
                          contains(d.banner(), "Bomb has been defused!"),
                      "bomb: you defuse it and the CTs win");
            }
        }
    }
    std::printf(g_fail ? "%d check(s) FAILED\n" : "all checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}
