#include "game/game.h"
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

static void run(Game &g, double secs, bool tickGame = true) {
    for (int i = 0, n = int(secs / 0.01 + .5); i < n; ++i) {
        if (tickGame) {
            g.tick(UserCmd{}, 0.01f);
        }
        g.updateEffects(0.01f);
    }
}

int main() {

    {
        Arsenal a;
        a.give(Id::Knife);
        a.give(Id::USP);
        a.give(Id::AK47);
        a.select(Id::AK47);
        Arsenal::Slotted st;
        CHECK(a.remove(Id::AK47, &st) && st.id == Id::AK47 && st.clip == 30 && st.reserve == 90,
              "remove returns the AK-47 with 30/90");
        CHECK(!a.owns(Id::AK47) && a.current() == Id::USP,
              "after removing the held primary the pistol is pulled out");
        CHECK(a.remove(Id::USP) && a.current() == Id::Knife, "no pistol either: knife in hand");
        CHECK(!a.remove(Id::AK47), "removing something you do not own fails");
    }

    Game g;
    g.init("", "", false);
    g.startMatch(
        [] {
            gm::Config c;
            c.mode = gm::Mode::Deathmatch;
            c.dmPlayers = 3;
            return c;
        }(),
        false,
        1);
    g.botManager().setCombat(false);
    g.botManager().setWander(false);
    run(g, 2.0);
    CHECK(!g.dead(), "the test player is alive");

    CHECK(g.arsenal().current() == Id::Glock18, "a new life starts with the pistol in hand");
    g.arsenal().selectSlot(2);
    run(g, 1.0);
    CHECK(g.droppableName() == "glock18",
          "pistol in hand: droppable \"%s\"",
          g.droppableName().c_str());
    g.arsenal().selectSlot(3);
    run(g, 1.0);
    CHECK(g.arsenal().current() == Id::Knife && g.droppableName().empty(),
          "knife in hand: nothing to drop");
    const size_t before = g.drops().size();
    CHECK(!g.dropWeapon() && g.drops().size() == before, "dropWeapon() refuses to throw the knife");
    g.arsenal().give(Id::AK47);
    g.arsenal().setAmmo(Id::AK47, 17, 55);
    run(g, 1.0);
    CHECK(g.droppableName() == "ak47", "AK-47 in hand: droppable");
    CHECK(g.dropWeapon(), "drop the AK-47");
    CHECK(!g.arsenal().owns(Id::AK47) && g.arsenal().current() != Id::AK47,
          "AK-47 left the inventory; now holding %s",
          name(g.arsenal().current()));
    CHECK(g.drops().size() == before + 1 && g.drops().back().id == Id::AK47 &&
              g.drops().back().clip == 17 && g.drops().back().reserve == 55,
          "the drop keeps 17/55 ammo");
    const WeaponDrop thrown = g.drops().back();
    run(g, 0.3, false);
    CHECK(g.drops().back().pos[2] != thrown.pos[2] || g.drops().back().pos[0] != thrown.pos[0],
          "it flies");
    run(g, 0.4);
    CHECK(!g.arsenal().owns(Id::AK47), "you do not instantly grab what you threw");

    run(g, 5.0, false);
    const WeaponDrop *rest = nullptr;
    for (const WeaponDrop &d : g.drops()) {
        if (d.id == Id::AK47) {
            rest = &d;
        }
    }
    CHECK(rest && rest->resting, "the AK-47 comes to rest");
    if (!rest) {
        printf("ABORT: no drop to continue with\n");
        return 1;
    }
    CHECK(rest && rest->pos[2] > -1.f && rest->pos[2] < 40.f,
          "...on the floor (z=%.1f)",
          rest ? rest->pos[2] : -999.f);

    {
        float px = g.player().origin[0], py = g.player().origin[1], pz = g.player().origin[2];
        g.teleportPlayer(rest->pos[0], rest->pos[1], pz, 0, 0);
        run(g, 2.5);
        CHECK(g.arsenal().owns(Id::AK47), "walking over it picks it up");
        CHECK(g.arsenal().clip(Id::AK47) == 17 && g.arsenal().count(Id::AK47) == 55,
              "with its old ammo (%d/%d)",
              g.arsenal().clip(Id::AK47),
              g.arsenal().count(Id::AK47));
        (void)px;
        (void)py;
    }

    {
        g.arsenal().give(Id::AK47);
        g.arsenal().setAmmo(Id::AK47, 30, 90);
        Id other = Id::M4A1;
        const float *o = g.player().origin;
        (void)o;

        g.arsenal().select(Id::AK47);
        run(g, 1.0);
        g.dropWeapon();
        g.arsenal().give(other);
        run(g, 2.5);
        const WeaponDrop *ak = nullptr;
        for (const WeaponDrop &d : g.drops()) {
            if (d.id == Id::AK47) {
                ak = &d;
            }
        }
        CHECK(ak != nullptr, "the AK-47 lies on the floor again");
        if (ak) {
            g.teleportPlayer(ak->pos[0], ak->pos[1], g.player().origin[2], 0, 0);
            run(g, 2.5);
            CHECK(!g.arsenal().owns(Id::AK47) && g.arsenal().owns(other),
                  "slot taken: no automatic pick-up");
            CHECK(g.pickupWeapon(true) && g.arsenal().owns(Id::AK47) && !g.arsenal().owns(other),
                  "pickup (E) swaps the M4A1 for the AK-47");
            bool m4 = false;
            for (const WeaponDrop &d : g.drops()) {
                if (d.id == other) {
                    m4 = true;
                }
            }
            CHECK(m4, "the M4A1 is now on the floor");
        }
    }

    {
        g.startMatch(
            [] {
                gm::Config c;
                c.mode = gm::Mode::Deathmatch;
                c.dmPlayers = 3;
                return c;
            }(),
            false,
            1);
        g.botManager().setCombat(false);
        g.botManager().setWander(false);
        run(g, 1.0);
        CHECK(g.drops().empty(), "a new match starts with a clean floor");
        CHECK(g.bots().size() >= 1, "there are bots");
        bot::Bot &b = *g.bots()[0];
        const Id gun = b.arsenal.inSlot(Slot::Primary) != Id::None ? b.arsenal.inSlot(Slot::Primary)
                                                                   : b.arsenal.inSlot(Slot::Pistol);
        const size_t n0 = g.drops().size();
        g.damage(kActorPlayer, b.id, 500.f, 0, Id::AK47);
        CHECK(!b.alive, "bot died");
        CHECK(g.drops().size() == n0 + 1 && g.drops().back().id == gun,
              "bot dropped its %s",
              name(gun));
    }

    {
        g.arsenal().give(Id::M4A1);
        const size_t n0 = g.drops().size();
        g.hurt(1000, false);
        CHECK(g.dead() && g.drops().size() == n0 + 1 && g.drops().back().id == Id::M4A1,
              "player died: M4A1 dropped");
        CHECK(!g.arsenal().owns(Id::M4A1), "...and is gone from the corpse's inventory");
    }
    {
        Game h;
        h.init("", "", false);
        h.startMatch(
            [] {
                gm::Config c;
                c.mode = gm::Mode::Deathmatch;
                c.dmPlayers = 2;
                return c;
            }(),
            true,
            1);
        h.hurt(1000, false);
        CHECK(h.dead() && h.drops().size() == 1 && h.drops().back().id == Id::USP,
              "no primary: the pistol (USP) is dropped");
    }

    printf("%s (%d failures)\n", fails ? "FAILED" : "ALL OK", fails);
    return fails ? 1 : 0;
}
