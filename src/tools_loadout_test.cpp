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

static void run(Game& g, float sec) {
    for (int i = 0, n = int(sec * 100.f); i < n; ++i) {
        g.tick(UserCmd{}, 0.01f);
    }
}

int main(int argc, char** argv) {
    const std::string assets = argc > 1 ? argv[1] : "assets/cstrike/";
    Game g;
    g.init(assets, "no_such_map", false);
    g.newGame(false, 0, 1);
    check(!g.lastLoadout().valid && !g.favoriteLoadout().valid,
          "nothing to rebuy / autobuy at the start");
    g.onCommand("rebuy");
    check(g.lastBuyResult() == eco::Result::Unknown, "rebuy with nothing remembered is refused");

    g.onCommand("money 16000");
    for (const char* c : {"buy ak47", "vesthelm", "buy hegrenade", "buy flashbang", "buy deagle"}) {
        g.onCommand(c);
    }
    check(g.arsenal().owns(cs::Id::AK47) && g.arsenal().owns(cs::Id::Deagle) &&
              g.economy().helmet(),
          "bought a kit by hand");
    g.onCommand("savebuy");
    const Game::Loadout fav = g.favoriteLoadout();
    check(fav.valid && fav.primary == cs::Id::AK47 && fav.pistol == cs::Id::Deagle && fav.helm &&
              fav.he == 1 && fav.flash == 1,
          "savebuy stores the carried loadout");
    check(g.takeLoadoutDirty() && !g.takeLoadoutDirty(), "dirty flag asks the engine to save once");

    g.hurt(500, false);
    check(g.dead(), "player dies");
    check(g.lastLoadout().primary == cs::Id::AK47 && g.lastLoadout().vest,
          "death snapshots the gear for rebuy");
    run(g, 4.f);
    check(!g.dead(), "respawned");
    check(g.economy().armor() == 0 && !g.arsenal().owns(cs::Id::HEGrenade),
          "armor and grenades are gone after dying");

    g.onCommand("money 16000");
    g.onCommand("rebuy");
    check(g.lastBuyResult() == eco::Result::Ok, "rebuy succeeds");
    check(g.arsenal().owns(cs::Id::AK47) && g.arsenal().owns(cs::Id::Deagle) &&
              g.economy().helmet() && g.arsenal().owns(cs::Id::HEGrenade) &&
              g.arsenal().owns(cs::Id::Flashbang),
          "rebuy restored weapons, armor and grenades");
    const int after = g.money();
    g.onCommand("rebuy");
    check(g.lastBuyResult() == eco::Result::AlreadyOwned && g.money() == after,
          "a second rebuy buys nothing and costs nothing");

    Game h;
    h.init(assets, "no_such_map", false);
    h.newGame(false, 0, 1);
    h.setLoadoutText(g.loadoutText());
    check(h.favoriteLoadout().primary == cs::Id::AK47 && h.favoriteLoadout().he == 1 &&
              h.lastLoadout().valid,
          "loadout.cfg round trip");
    h.onCommand("money 1100");
    h.onCommand("autobuy");
    check(!h.arsenal().owns(cs::Id::AK47) && h.arsenal().owns(cs::Id::Deagle) &&
              h.lastBuyResult() == eco::Result::Ok,
          "autobuy skips what it cannot afford and buys the rest");
    h.onCommand("money 0");
    h.onCommand("autobuy");
    check(h.lastBuyResult() == eco::Result::NoMoney, "autobuy with no money reports it");

    check(!h.autoBuyEnabled(), "auto-buy per round is off by default");
    h.onCommand("autobuy_toggle");
    check(h.autoBuyEnabled() && h.loadoutText().find("autobuy=1") != std::string::npos,
          "toggle turns it on and it is saved");

    std::printf(g_fail ? "%d FAILED\n" : "all loadout checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}
