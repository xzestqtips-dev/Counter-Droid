#include "game/game.h"
#include "game/economy.h"
#include <cstdio>
using namespace eco;
using cs::Id;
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

    struct P {
        Id id;
        int price;
    } prices[] = {{Id::Glock18, 400},   {Id::USP, 500},       {Id::P228, 600},   {Id::Deagle, 650},
                  {Id::Elite, 800},     {Id::FiveSeven, 750}, {Id::M3, 1700},    {Id::XM1014, 3000},
                  {Id::MAC10, 1400},    {Id::TMP, 1250},      {Id::MP5N, 1500},  {Id::UMP45, 1700},
                  {Id::P90, 2350},      {Id::Galil, 2000},    {Id::Famas, 2250}, {Id::AK47, 2500},
                  {Id::M4A1, 3100},     {Id::SG552, 3500},    {Id::AUG, 3500},   {Id::Scout, 2750},
                  {Id::AWP, 4750},      {Id::G3SG1, 5000},    {Id::SG550, 4200}, {Id::M249, 5750},
                  {Id::HEGrenade, 300}, {Id::Flashbang, 200}, {Id::Smoke, 300}};

    bool allPrices = true;
    for (const P &p : prices) {
        if (cs::def(p.id).price != p.price) {
            allPrices = false;
            printf("  price mismatch %s: %d != %d\n", cs::name(p.id), cs::def(p.id).price, p.price);
        }
    }
    CHECK(allPrices, "weapon price table matches CS 1.6");

    Economy e;
    CHECK(e.money() == 800, "start money 800");
    e.add(100000);
    CHECK(e.money() == 16000, "money capped at 16000 (got %d)", e.money());
    e.setMoney(99999);
    CHECK(e.money() == 16000, "setMoney capped at 16000");
    e.setMoney(15900);
    e.onKill(Id::Knife);
    CHECK(e.money() == 16000, "knife kill reward (1500) is clamped at the cap");
    e.setMoney(100);
    e.add(-500);
    CHECK(e.money() == 0, "money never goes negative");

    {
        cs::Arsenal a;
        a.give(Id::Knife);
        Economy m;
        m.setMoney(2499);
        CHECK(m.buyWeapon(a, Team::T, Id::AK47) == Result::NoMoney && !a.owns(Id::AK47) &&
                  m.money() == 2499,
              "AK-47 with $2499: refused, nothing taken");
        m.setMoney(2500);
        CHECK(m.buyWeapon(a, Team::T, Id::AK47) == Result::Ok && a.owns(Id::AK47) && m.money() == 0,
              "AK-47 with $2500: bought, money 0");
        m.setMoney(5000);
        CHECK(m.buyWeapon(a, Team::T, Id::AK47) == Result::AlreadyOwned && m.money() == 5000,
              "buying the same primary twice is refused");
        CHECK(allowedFor(Id::M4A1, Team::T) && allowedFor(Id::AK47, Team::CT),
              "T can buy the M4A1 and CT the AK-47");
        {
            cs::Arsenal c;
            Economy z;
            z.setMoney(6000);
            CHECK(z.buyWeapon(c, Team::CT, Id::AK47) == Result::Ok &&
                      z.buyWeapon(c, Team::T, Id::USP) == Result::Ok,
                  "CT buys AK-47, T buys USP");
        }
        CHECK(m.buyWeapon(a, Team::T, Id::Galil) == Result::Ok && a.owns(Id::Galil) &&
                  !a.owns(Id::AK47),
              "a new primary replaces the old one");
        CHECK(m.buyWeapon(a, Team::T, Id::Knife) == Result::Unknown, "knife is not for sale");
    }

    {
        cs::Arsenal a;
        Economy m;
        m.setMoney(2000);
        CHECK(m.buyWeapon(a, Team::CT, Id::Flashbang) == Result::Ok && a.count(Id::Flashbang) == 1,
              "first flashbang: count 1");
        CHECK(m.buyWeapon(a, Team::CT, Id::Flashbang) == Result::Ok && a.count(Id::Flashbang) == 2,
              "second flashbang: count 2");
        CHECK(m.buyWeapon(a, Team::CT, Id::Flashbang) == Result::AlreadyOwned && m.money() == 1600,
              "third flashbang refused (max 2), $1600 left");
        CHECK(m.buyWeapon(a, Team::CT, Id::HEGrenade) == Result::Ok &&
                  m.buyWeapon(a, Team::CT, Id::HEGrenade) == Result::AlreadyOwned,
              "HE grenade max 1");
    }

    {
        cs::Arsenal a;
        Economy m;
        m.setMoney(10000);
        m.buyWeapon(a, Team::T, Id::AK47);
        CHECK(m.buyAmmo(a, cs::Slot::Primary) == Result::AmmoFull, "full reserve: no ammo sale");
        a.slot(Id::AK47);
        cs::Arsenal b;
        Economy n;
        n.setMoney(10);
        CHECK(n.buyAmmo(b, cs::Slot::Primary) == Result::NoWeapon, "no weapon: no ammo sale");
    }

    {
        Economy m;
        m.setMoney(5000);
        CHECK(m.buyItem(Item::Vest, Team::T) == Result::Ok && m.armor() == 100 && m.money() == 4350,
              "kevlar $650");
        CHECK(m.buyItem(Item::Vest, Team::T) == Result::AlreadyOwned, "second kevlar refused");
        CHECK(m.buyItem(Item::VestHelm, Team::T) == Result::Ok && m.helmet() && m.money() == 4000,
              "helmet upgrade costs $350 when you have the vest");
        Economy k;
        k.setMoney(5000);
        k.buyItem(Item::VestHelm, Team::T);
        CHECK(k.money() == 4000 && k.armor() == 100 && k.helmet(),
              "kevlar+helmet from scratch $1000");
        CHECK(m.buyItem(Item::Defuser, Team::T) == Result::WrongTeam, "T cannot buy a defuse kit");
        CHECK(m.buyItem(Item::Defuser, Team::CT) == Result::Ok && m.defuser() && m.money() == 3800,
              "defuse kit $200 for CT");
        CHECK(m.buyItem(Item::NVGs, Team::CT) == Result::Ok && m.money() == 2550,
              "night vision $1250");
        m.onDeath();
        CHECK(m.armor() == 0 && !m.helmet() && !m.defuser() && !m.nvgs(),
              "equipment lost on death");
    }

    CHECK(killReward(Id::AK47) == 300 && killReward(Id::Knife) == 1500 &&
              killReward(Id::M3) == 900 && killReward(Id::MP5N) == 600 &&
              killReward(Id::AWP) == 100,
          "kill rewards: rifle 300, knife 1500, shotgun 900, SMG 600, AWP 100");
    {
        Economy m;
        m.setMoney(0);
        int a = m.onRoundEnd(false), b = m.onRoundEnd(false), c = m.onRoundEnd(false),
            d = m.onRoundEnd(false), f = m.onRoundEnd(false), g = m.onRoundEnd(false);
        CHECK(a == 1400 && b == 1900 && c == 2400 && d == 2900 && f == 3400 && g == 3400,
              "loss bonus 1400, 1900, 2400, 2900, 3400, then capped (%d %d %d %d %d %d)",
              a,
              b,
              c,
              d,
              f,
              g);
        m.setMoney(0);
        CHECK(m.onRoundEnd(true) == 3250 && m.lossStreak() == 0,
              "round win 3250 resets the loss streak");
        m.setMoney(15000);
        CHECK(m.onRoundEnd(true) == 1000 && m.money() == 16000,
              "round reward is clamped at 16000 (granted only %d)",
              1000);
    }

    {
        Game g;
        g.init("", "", false);
        CHECK(g.money() == 800 && g.arsenal().owns(Id::Glock18) && g.arsenal().owns(Id::Knife) &&
                  !g.arsenal().owns(Id::AK47),
              "real start: $800, knife + glock, no rifle");
        g.onCommand("buy ak47");
        CHECK(g.lastBuyResult() == Result::NoMoney, "buy ak47 with $800 -> not enough money");
        g.onCommand("money 20000");
        CHECK(g.money() == 16000, "console 'money 20000' ends at the 16000 cap");
        g.onCommand("buy ak47");
        CHECK(g.lastBuyResult() == Result::Ok && g.arsenal().current() == Id::AK47 &&
                  g.money() == 13500,
              "buy ak47 -> bought and equipped, $13500 left");
        g.onCommand("flash");
        g.onCommand("buy flash");
        CHECK(g.arsenal().count(Id::Flashbang) == 1, "buy flash -> flashbang");
        g.onCommand("spawn_ct");
        CHECK(g.isCT() && g.arsenal().owns(Id::Glock18), "switching sides keeps your weapons");
        g.onCommand("buy m4a1");
        CHECK(g.lastBuyResult() == Result::Ok, "CT buys the M4A1");
        float t = 0;
        UserCmd c;
        while (t < eco::kBuyTime + 1.f) {
            g.tick(c, 0.1f);
            t += 0.1f;
        }
        g.onCommand("buy awp");
        CHECK(g.lastBuyResult() == Result::BuyTimeOver, "after 90 s the buy time is over");
        g.newRound();
        g.onCommand("buy awp");
        CHECK(g.lastBuyResult() == Result::Ok, "a new round re-opens buying");
    }

    printf(fails ? "\n%d FAILED\n" : "\nall economy checks passed\n", fails);
    return fails ? 1 : 0;
}
