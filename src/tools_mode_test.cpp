// Headless check of the game modes: ./mode_test [assets dir/] [map]
// Classic (teams, freeze, rounds, match end) and Deathmatch (free for all, frags, respawn, match end).
#include <cmath>
#include <cstdio>
#include <string>
#include "game/game.h"

static int g_fail = 0;
static void check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) ++g_fail; }
static void run(Game& g, float sec, const UserCmd& c = UserCmd{}) { for (int i = 0, n = int(sec * 100.f); i < n; ++i) g.tick(c, 0.01f); }
static void killSide(Game& g, bool ct) { for (const auto& b : g.bots()) if (b->ct == ct && b->alive) g.damage(kActorPlayer, b->id, 500.f, 2, cs::Id::AK47); }
static bool contains(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }

int main(int argc, char** argv) {
    const std::string assets = argc > 1 ? argv[1] : "assets/";
    const std::string mapName = argc > 2 ? argv[2] : "de_dust2";

    // ---------------------------------------------------------------- Classic
    gm::Config cl; cl.mode = gm::Mode::Classic; cl.perTeam = 5; cl.freezeTime = 3.f; cl.roundTime = 30.f; cl.endDelay = 2.f; cl.matchEndDelay = 3.f; cl.winRounds = 2;
    {
        Game g; g.init(assets, mapName, false); g.startMatch(cl, false, 1);       // you = T
        check(g.modeActive() && !g.freeForAll(), "Classic is on, teams matter");
        check(g.bots().size() == 9 && g.botManager().count(false) == 4 && g.botManager().count(true) == 5, "5v5: you + 4 mates (T) vs 5 enemies (CT)");
        check(g.aliveCount(false) == 5 && g.aliveCount(true) == 5, "everybody alive at the start");
        check(g.phase() == gm::Phase::Freeze && g.roundNumber() == 1, "round 1 starts frozen");
        const float p0[3] = {g.player().origin[0], g.player().origin[1], g.player().origin[2]};
        const float b0[3] = {g.bots()[0]->origin[0], g.bots()[0]->origin[1], g.bots()[0]->origin[2]};
        UserCmd fwd; fwd.forwardmove = 250.f; fwd.fire = true;
        run(g, 2.f, fwd);
        check(std::fabs(g.player().origin[0] - p0[0]) < 1.f && std::fabs(g.player().origin[1] - p0[1]) < 1.f, "you cannot move during the freeze time");
        check(std::fabs(g.bots()[0]->origin[0] - b0[0]) < 1.f && std::fabs(g.bots()[0]->origin[1] - b0[1]) < 1.f, "bots hold still during the freeze time");
        run(g, 1.5f);
        check(g.phase() == gm::Phase::Live, "freeze ends, the round goes live");
        run(g, 3.f, fwd);
        check(std::hypot(g.player().origin[0] - p0[0], g.player().origin[1] - p0[1]) > 20.f, "you can move once it is live");

        killSide(g, true); run(g, 0.05f);
        check(g.phase() == gm::Phase::RoundEnd && g.teamWins(false) == 1 && g.teamWins(true) == 0, "CT wiped: T win the round");
        check(contains(g.banner(), "Terrorists win the round"), "banner announces the winner");
        run(g, 2.2f);
        check(g.phase() == gm::Phase::Freeze && g.roundNumber() == 2, "next round starts");
        check(g.aliveCount(false) == 5 && g.aliveCount(true) == 5, "the dead are back for round 2");
        bool full = true; for (const auto& b : g.bots()) full = full && b->health == 100;
        check(full && g.health() == 100, "everybody at full health");

        run(g, 3.5f);                                                              // live
        for (const auto& b : g.bots()) if (b->ct) { g.damage(b->id, kActorPlayer, 500.f, 2, cs::Id::AK47); break; }   // a CT bot kills you
        check(g.dead(), "you can die");
        run(g, 5.f);
        check(g.dead() && g.phase() == gm::Phase::Live, "dead players do not respawn in the middle of a round");
        killSide(g, true); run(g, 0.05f);
        check(g.phase() == gm::Phase::MatchEnd, "the round ends when your mates win it while you are dead (it was win number 2: match over)");
        check(g.teamWins(false) == 2 && contains(g.banner(), "win the match"), "second win takes the match (winRounds 2)");
        check(g.phase() == gm::Phase::MatchEnd || g.phase() == gm::Phase::RoundEnd, "match over");
        run(g, 3.2f);
        check(g.roundNumber() == 1 && g.teamWins(false) == 0 && !g.dead() && g.phase() == gm::Phase::Freeze, "a new match starts after the match-end delay");
    }
    {   // time up: CT win
        gm::Config c = cl; c.roundTime = 2.f; c.winRounds = 5;
        Game g; g.init(assets, mapName, false); g.startMatch(c, false, 4);
        run(g, 3.2f); run(g, 2.2f);
        check(g.teamWins(true) == 1 || g.phase() == gm::Phase::RoundEnd || g.roundNumber() >= 2, "time up ends the round");
    }
    {   // wiping the player's own team
        Game g; g.init(assets, mapName, false); g.startMatch(cl, true, 1);        // you = CT
        run(g, 3.5f);
        for (const auto& b : g.bots()) if (!b->ct) g.damage(kActorPlayer, b->id, 500.f, 2, cs::Id::M4A1);
        run(g, 0.05f);
        check(g.teamWins(true) == 1 && contains(g.banner(), "Counter-Terrorists win the round"), "CT player: CT win the round");
    }
    {   // 1v1 and the biggest size
        gm::Config c = cl; c.perTeam = 1;
        Game g; g.init(assets, mapName, false); g.startMatch(c, true, 1);
        check(g.bots().size() == 1 && g.botManager().count(false) == 1, "1v1: one enemy bot");
        c.perTeam = 99; Game h; h.init(assets, mapName, false); h.startMatch(c, true, 1);
        check(int(h.bots().size()) == 23, "team size is clamped to 12v12 (23 bots)");
    }
    {   // bots alone decide rounds
        gm::Config c = cl; c.perTeam = 3; c.winRounds = 99; c.roundTime = 40.f;
        Game g; g.init(assets, mapName, false); g.startMatch(c, false, 0);
        UserCmd idle; run(g, 90.f, idle);
        check(g.roundNumber() >= 2, "rounds advance on their own with bots fighting");
        int k = 0; for (const auto& b : g.bots()) k += b->kills;
        check(k > 0, "bots kill each other across the teams");
    }

    // ---------------------------------------------------------------- Deathmatch
    gm::Config dm; dm.mode = gm::Mode::Deathmatch; dm.dmPlayers = 6; dm.fragLimit = 3; dm.timeLimit = 60.f; dm.matchEndDelay = 3.f;
    {
        Game g; g.init(assets, mapName, false); g.startMatch(dm, true, 1);
        check(g.modeActive() && g.freeForAll(), "Deathmatch is on: free for all");
        check(g.bots().size() == 5 && g.phase() == gm::Phase::Live, "6 players: you + 5 bots, live straight away");
        // same-side bots can hurt each other, you can hurt a same-side bot
        const bot::Bot* a = nullptr; const bot::Bot* b = nullptr;
        for (const auto& x : g.bots()) for (const auto& y : g.bots()) if (x.get() != y.get() && x->ct == y->ct && !a) { a = x.get(); b = y.get(); }
        check(a && g.damage(a->id, b->id, 10.f, 2, cs::Id::AK47) == false && b->health < 100, "a bot damages a bot wearing the same model (no teams)");
        bot::Bot* mate = nullptr; for (const auto& x : g.bots()) if (x->ct == g.isCT()) { mate = x.get(); break; }
        check(mate && g.damage(kActorPlayer, mate->id, 500.f, 2, cs::Id::AK47) && !mate->alive, "you can kill a bot of your own side");
        check(g.kills() == 1, "that counts as a frag");
        run(g, 3.2f);
        check(mate->alive && mate->health == 100, "dead bots respawn after the delay");
        g.damage(g.bots()[2]->id, kActorPlayer, 500.f, 2, cs::Id::AK47);
        check(g.dead(), "you die");
        run(g, 3.2f);
        check(!g.dead() && g.health() == 100, "and respawn after the delay");
        const int fr = g.kills();
        for (const auto& x : g.bots()) { if (g.kills() >= dm.fragLimit) break; if (x->alive) g.damage(kActorPlayer, x->id, 500.f, 2, cs::Id::AK47); }
        run(g, 0.05f);
        check(g.kills() > fr && g.phase() == gm::Phase::MatchEnd && contains(g.banner(), "You win"), "reaching the frag limit wins the match");
        run(g, 3.2f);
        check(g.phase() == gm::Phase::Live && g.kills() == 0 && !contains(g.banner(), "win"), "the next match starts");
    }
    {   // bots fight each other regardless of the side
        gm::Config c = dm; c.dmPlayers = 9; c.fragLimit = 1000; c.timeLimit = 500.f;
        Game g; g.init(assets, mapName, false); g.startMatch(c, false, 0);
        run(g, 120.f);
        int k = 0, d = 0; for (const auto& b : g.bots()) { k += b->kills; d += b->deaths; }
        check(k > 20, "bots score frags against each other");
        int alive = 0; for (const auto& b : g.bots()) alive += b->alive;
        check(d > int(g.bots().size()) && alive >= 1, "dead bots keep coming back (some died more than once)");
        const auto st = g.standings();
        bool sorted = true; for (size_t i = 1; i < st.size(); ++i) sorted = sorted && st[i - 1].kills >= st[i].kills;
        check(st.size() == 9 && sorted, "standings: everybody, best first");
    }
    {   // time limit
        gm::Config c = dm; c.fragLimit = 1000; c.timeLimit = 2.f;
        Game g; g.init(assets, mapName, false); g.startMatch(c, true, 4);
        run(g, 2.3f);
        check(g.phase() == gm::Phase::MatchEnd, "time limit ends the match");
    }
    {   // newGame turns modes off again (practice setup)
        Game g; g.init(assets, mapName, false); g.startMatch(dm, true, 1); g.newGame(true, 4, 1);
        check(!g.modeActive() && !g.freeForAll() && g.bots().size() == 4, "newGame = old practice setup, modes off");
    }
    std::printf(g_fail ? "%d check(s) FAILED\n" : "all checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}
