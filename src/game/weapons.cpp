// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).
#include "game/weapons.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace cs {

namespace {
WeaponDef g_defs[int(Id::Count)];
bool g_init = false;

void tiers(WeaponDef &d, std::initializer_list<Tier> t) {
    d.nTiers = 0;
    for (const Tier &x : t) {
        d.tiers[d.nTiers++] = x;
    }
}

void tiersAlt(WeaponDef &d, std::initializer_list<Tier> t) {
    d.nTiersAlt = 0;
    for (const Tier &x : t) {
        d.tiersAlt[d.nTiersAlt++] = x;
    }
}

void kicks(WeaponDef &d, std::initializer_list<KickRule> t) {
    d.nKicks = 0;
    for (const KickRule &x : t) {
        d.kicks[d.nKicks++] = x;
    }
}

WeaponDef W(Id id,
            const char *n,
            Slot s,
            Bullet b,
            int clip,
            int rmax,
            int price,
            float dmg,
            float rm,
            int pen,
            float dist,
            float cyc,
            float rel,
            float spd) {
    WeaponDef d{};
    d.id = id;
    d.name = n;
    d.slot = s;
    d.bullet = b;
    d.clip = clip;
    d.reserveMax = rmax;
    d.price = price;
    d.damage = d.damageAlt = dmg;
    d.rangeMod = d.rangeModAlt = rm;
    d.penetration = pen;
    d.distance = dist;
    d.cycle = d.cycleAlt = cyc;
    d.reload = rel;
    d.maxSpeed = d.maxSpeedZoom = spd;
    d.automatic = false;
    d.acc = AccModel::Fixed;
    d.accInit = 0;
    d.accCap = 1;
    return d;
}

void put(const WeaponDef &d) {
    g_defs[int(d.id)] = d;
}

constexpr KickRule
K(Cond c, float a, float u0, float l0, float um, float lm, float ux, float lx, int dc) {
    return {c, a, u0, l0, um, lm, ux, lx, dc};
}

constexpr Tier T(Cond c, float a, float base, float mul) {
    return {c, a, base, mul};
}

void init() {
    if (g_init) {
        return;
    }
    g_init = true;
    const Cond A = Cond::Air, S = Cond::SpeedGt, D = Cond::Duck, N = Cond::Always;
    WeaponDef d;

    d = W(Id::AK47,
          "ak47",
          Slot::Primary,
          Bullet::B762,
          30,
          90,
          2500,
          36,
          .98f,
          2,
          8192,
          .0955f,
          2.45f,
          221);
    d.automatic = true;
    d.acc = AccModel::Cubic;
    d.accInit = .2f;
    d.accDiv = 200;
    d.accOff = .35f;
    d.accCap = 1.25f;
    tiers(d, {T(A, 0, .04f, .4f), T(S, 140, .04f, .07f), T(N, 0, 0, .0275f)});
    kicks(d,
          {K(S, 0, 1.5f, .45f, .225f, .05f, 6.5f, 2.5f, 7),
           K(A, 0, 2, 1, .5f, .35f, 9, 6, 5),
           K(D, 0, .9f, .35f, .15f, .025f, 5.5f, 1.5f, 9),
           K(N, 0, 1, .375f, .175f, .0375f, 5.75f, 1.75f, 8)});
    put(d);

    d = W(Id::AUG,
          "aug",
          Slot::Primary,
          Bullet::B556,
          30,
          90,
          3500,
          32,
          .96f,
          2,
          8192,
          .0825f,
          3.3f,
          240);
    d.automatic = true;
    d.cycleAlt = .135f;
    d.acc = AccModel::Cubic;
    d.accInit = .2f;
    d.accDiv = 215;
    d.accOff = .3f;
    d.accCap = 1;
    d.zoomLevels[0] = 55;
    tiers(d, {T(A, 0, .035f, .4f), T(S, 140, .035f, .07f), T(N, 0, 0, .02f)});
    kicks(d,
          {K(S, 0, 1, .45f, .275f, .05f, 4, 2.5f, 7),
           K(A, 0, 1.25f, .45f, .22f, .18f, 5.5f, 4, 5),
           K(D, 0, .575f, .325f, .2f, .011f, 3.25f, 2, 8),
           K(N, 0, .625f, .375f, .25f, .0125f, 3.5f, 2.25f, 8)});
    put(d);

    d = W(Id::SG552,
          "sg552",
          Slot::Primary,
          Bullet::B556,
          30,
          90,
          3500,
          33,
          .955f,
          2,
          8192,
          .0825f,
          3.0f,
          235);
    d.automatic = true;
    d.cycleAlt = .135f;
    d.maxSpeedZoom = 200;
    d.acc = AccModel::Cubic;
    d.accInit = .2f;
    d.accDiv = 220;
    d.accOff = .3f;
    d.accCap = 1;
    d.zoomLevels[0] = 55;
    tiers(d, {T(A, 0, .035f, .45f), T(S, 140, .035f, .075f), T(N, 0, 0, .02f)});
    kicks(d,
          {K(S, 0, 1, .45f, .28f, .04f, 4.25f, 2.5f, 7),
           K(A, 0, 1.25f, .45f, .22f, .18f, 6, 4, 5),
           K(D, 0, .6f, .35f, .2f, .0125f, 3.7f, 2, 10),
           K(N, 0, .625f, .375f, .25f, .0125f, 4, 2.25f, 9)});
    put(d);

    d = W(Id::M4A1,
          "m4a1",
          Slot::Primary,
          Bullet::B556,
          30,
          90,
          3100,
          32,
          .97f,
          2,
          8192,
          .0875f,
          3.05f,
          230);
    d.automatic = true;
    d.damageAlt = 33;
    d.rangeModAlt = .95f;
    d.acc = AccModel::Cubic;
    d.accInit = .2f;
    d.accDiv = 220;
    d.accOff = .3f;
    d.accCap = 1;
    tiers(d, {T(A, 0, .035f, .4f), T(S, 140, .035f, .07f), T(N, 0, 0, .02f)});
    tiersAlt(d, {T(A, 0, .035f, .4f), T(S, 140, .035f, .07f), T(N, 0, 0, .025f)});
    kicks(d,
          {K(S, 0, 1, .45f, .28f, .045f, 3.75f, 3, 7),
           K(A, 0, 1.2f, .5f, .23f, .15f, 5.5f, 3.5f, 6),
           K(D, 0, .6f, .3f, .2f, .0125f, 3.25f, 2, 7),
           K(N, 0, .65f, .35f, .25f, .015f, 3.5f, 2.25f, 7)});
    put(d);

    d = W(Id::Galil,
          "galil",
          Slot::Primary,
          Bullet::B556,
          35,
          90,
          2000,
          30,
          .98f,
          2,
          8192,
          .0875f,
          2.45f,
          240);
    d.automatic = true;
    d.acc = AccModel::Cubic;
    d.accInit = .2f;
    d.accDiv = 200;
    d.accOff = .35f;
    d.accCap = 1.25f;
    tiers(d, {T(A, 0, .04f, .3f), T(S, 140, .04f, .07f), T(N, 0, 0, .0375f)});
    kicks(d,
          {K(S, 0, 1, .45f, .28f, .045f, 3.75f, 3, 7),
           K(A, 0, 1.2f, .5f, .23f, .15f, 5.5f, 3.5f, 6),
           K(D, 0, .6f, .3f, .2f, .0125f, 3.25f, 2, 7),
           K(N, 0, .65f, .35f, .25f, .015f, 3.5f, 2.25f, 7)});
    put(d);

    d = W(Id::Famas,
          "famas",
          Slot::Primary,
          Bullet::B556,
          25,
          90,
          2250,
          30,
          .96f,
          2,
          8192,
          .0825f,
          3.3f,
          240);
    d.automatic = true;
    d.damageAlt = 34;
    d.acc = AccModel::Cubic;
    d.accInit = .2f;
    d.accDiv = 215;
    d.accOff = .3f;
    d.accCap = 1;
    tiers(d, {T(A, 0, .03f, .3f), T(S, 140, .03f, .07f), T(N, 0, 0, .02f)});
    kicks(d,
          {K(S, 0, 1, .45f, .275f, .05f, 4, 2.5f, 7),
           K(A, 0, 1.25f, .45f, .22f, .18f, 5.5f, 4, 5),
           K(D, 0, .575f, .325f, .2f, .011f, 3.25f, 2, 8),
           K(N, 0, .625f, .375f, .25f, .0125f, 3.5f, 2.25f, 8)});
    put(d);

    d = W(Id::M249,
          "m249",
          Slot::Primary,
          Bullet::B556,
          100,
          200,
          5750,
          32,
          .97f,
          2,
          8192,
          .1f,
          4.7f,
          220);
    d.automatic = true;
    d.acc = AccModel::Cubic;
    d.accInit = .2f;
    d.accDiv = 175;
    d.accOff = .4f;
    d.accCap = .9f;
    tiers(d, {T(A, 0, .045f, .5f), T(S, 140, .045f, .095f), T(N, 0, 0, .03f)});
    kicks(d,
          {K(A, 0, 1.8f, .65f, .45f, .125f, 5, 3.5f, 8),
           K(S, 0, 1.1f, .5f, .3f, .06f, 4, 3, 8),
           K(D, 0, .75f, .325f, .25f, .025f, 3.5f, 2.5f, 9),
           K(N, 0, .8f, .35f, .3f, .03f, 3.75f, 3, 9)});
    put(d);

    d = W(Id::MAC10,
          "mac10",
          Slot::Primary,
          Bullet::B45acp,
          30,
          100,
          1400,
          29,
          .82f,
          1,
          8192,
          .07f,
          3.15f,
          250);
    d.automatic = true;
    d.acc = AccModel::Cubic;
    d.accInit = .15f;
    d.accDiv = 200;
    d.accOff = .6f;
    d.accCap = 1.65f;
    tiers(d, {T(A, 0, 0, .375f), T(N, 0, 0, .03f)});
    kicks(d,
          {K(A, 0, 1.3f, .55f, .4f, .05f, 4.75f, 3.75f, 5),
           K(S, 0, .9f, .45f, .25f, .035f, 3.5f, 2.75f, 7),
           K(D, 0, .75f, .4f, .175f, .03f, 2.75f, 2.5f, 10),
           K(N, 0, .775f, .425f, .2f, .03f, 3, 2.75f, 9)});
    put(d);

    d = W(Id::TMP,
          "tmp",
          Slot::Primary,
          Bullet::B9mm,
          30,
          120,
          1250,
          20,
          .85f,
          1,
          8192,
          .07f,
          2.12f,
          250);
    d.automatic = true;
    d.acc = AccModel::Cubic;
    d.accInit = .2f;
    d.accDiv = 200;
    d.accOff = .55f;
    d.accCap = 1.4f;
    tiers(d, {T(A, 0, 0, .25f), T(N, 0, 0, .03f)});
    kicks(d,
          {K(A, 0, 1.1f, .5f, .35f, .045f, 4.5f, 3.5f, 6),
           K(S, 0, .8f, .4f, .2f, .03f, 3, 2.5f, 7),
           K(D, 0, .7f, .35f, .125f, .025f, 2.5f, 2, 10),
           K(N, 0, .725f, .375f, .15f, .025f, 2.75f, 2.25f, 9)});
    put(d);

    d = W(Id::MP5N,
          "mp5",
          Slot::Primary,
          Bullet::B9mm,
          30,
          120,
          1500,
          26,
          .84f,
          1,
          8192,
          .075f,
          2.63f,
          250);
    d.automatic = true;
    d.acc = AccModel::Square;
    d.accInit = 0;
    d.accDiv = 220.1f;
    d.accOff = .45f;
    d.accCap = .75f;
    tiers(d, {T(A, 0, 0, .2f), T(N, 0, 0, .04f)});
    kicks(d,
          {K(A, 0, .9f, .475f, .35f, .0425f, 5, 3, 6),
           K(S, 0, .5f, .275f, .2f, .03f, 3, 2, 10),
           K(D, 0, .225f, .15f, .1f, .015f, 2, 1, 10),
           K(N, 0, .25f, .175f, .125f, .02f, 2.25f, 1.25f, 10)});
    put(d);

    d = W(Id::UMP45,
          "ump45",
          Slot::Primary,
          Bullet::B45acp,
          25,
          100,
          1700,
          30,
          .82f,
          1,
          8192,
          .1f,
          3.5f,
          250);
    d.automatic = true;
    d.acc = AccModel::Square;
    d.accInit = 0;
    d.accDiv = 210;
    d.accOff = .5f;
    d.accCap = 1;
    tiers(d, {T(A, 0, 0, .24f), T(N, 0, 0, .04f)});
    kicks(d,
          {K(A, 0, .125f, .65f, .55f, .0475f, 5.5f, 4, 10),
           K(S, 0, .55f, .3f, .225f, .03f, 3.5f, 2.5f, 10),
           K(D, 0, .25f, .175f, .125f, .02f, 2.25f, 1.25f, 10),
           K(N, 0, .275f, .2f, .15f, .0225f, 2.5f, 1.5f, 10)});
    put(d);

    d = W(Id::P90,
          "p90",
          Slot::Primary,
          Bullet::B57,
          50,
          100,
          2350,
          21,
          .885f,
          1,
          8192,
          .066f,
          3.4f,
          245);
    d.automatic = true;
    d.acc = AccModel::Square;
    d.accInit = .2f;
    d.accDiv = 175;
    d.accOff = .45f;
    d.accCap = 1;
    tiers(d, {T(A, 0, 0, .3f), T(S, 170, 0, .115f), T(N, 0, 0, .045f)});
    kicks(d,
          {K(A, 0, .9f, .45f, .35f, .04f, 5.25f, 3.5f, 4),
           K(S, 0, .45f, .3f, .2f, .0275f, 4, 2.25f, 7),
           K(D, 0, .275f, .2f, .125f, .02f, 3, 1, 9),
           K(N, 0, .3f, .225f, .125f, .02f, 3.25f, 1.25f, 8)});
    put(d);

    auto pistol = [&](Id id,
                      const char *n,
                      Bullet b,
                      int clip,
                      int rmax,
                      int price,
                      float dmg,
                      float rm,
                      int pen,
                      float dist,
                      float cyc,
                      float rel,
                      float init,
                      float t,
                      float m,
                      float mn,
                      std::initializer_list<Tier> tt) {
        WeaponDef p =
            W(id, n, Slot::Pistol, b, clip, rmax, price, dmg, rm, pen, dist, cyc, rel, 250);
        p.acc = AccModel::PistolTime;
        p.accInit = init;
        p.accT = t;
        p.accM = m;
        p.accMin = mn;
        p.accCap = init;
        tiers(p, tt);
        kicks(p, {K(N, 0, 2, 0, 0, 0, 0, 0, 0)});
        return p;
    };
    put(pistol(Id::Deagle,
               "deagle",
               Bullet::B50ae,
               7,
               35,
               650,
               54,
               .81f,
               2,
               4096,
               .3f,
               2.2f,
               .9f,
               .4f,
               .35f,
               .55f,
               {T(A, 0, 0, 1.5f), T(S, 0, 0, .25f), T(D, 0, 0, .115f), T(N, 0, 0, .13f)}));
    put(pistol(Id::Elite,
               "elite",
               Bullet::B9mm,
               30,
               120,
               800,
               36,
               .75f,
               1,
               8192,
               .2f,
               4.5f,
               .88f,
               .325f,
               .275f,
               .55f,
               {T(A, 0, 0, 1.3f), T(S, 0, 0, .175f), T(D, 0, 0, .08f), T(N, 0, 0, .1f)}));
    put(pistol(Id::P228,
               "p228",
               Bullet::B357sig,
               13,
               52,
               600,
               32,
               .8f,
               1,
               4096,
               .2f,
               2.7f,
               .9f,
               .325f,
               .3f,
               .6f,
               {T(A, 0, 0, 1.5f), T(S, 0, 0, .255f), T(D, 0, 0, .075f), T(N, 0, 0, .15f)}));
    put(pistol(Id::FiveSeven,
               "fiveseven",
               Bullet::B57,
               20,
               100,
               750,
               20,
               .885f,
               1,
               4096,
               .2f,
               2.7f,
               .92f,
               .275f,
               .25f,
               .725f,
               {T(A, 0, 0, 1.5f), T(S, 0, 0, .255f), T(D, 0, 0, .075f), T(N, 0, 0, .15f)}));
    d = pistol(Id::USP,
               "usp",
               Bullet::B45acp,
               12,
               100,
               500,
               34,
               .79f,
               1,
               4096,
               .225f,
               2.7f,
               .92f,
               .3f,
               .275f,
               .6f,
               {T(A, 0, 0, 1.3f), T(S, 0, 0, .25f), T(D, 0, 0, .125f), T(N, 0, 0, .15f)});
    d.damageAlt = 30;
    tiersAlt(d, {T(A, 0, 0, 1.2f), T(S, 0, 0, .225f), T(D, 0, 0, .08f), T(N, 0, 0, .1f)});
    put(d);
    d = pistol(Id::Glock18,
               "glock18",
               Bullet::B9mm,
               20,
               120,
               400,
               25,
               .75f,
               1,
               8192,
               .2f,
               2.2f,
               .9f,
               .325f,
               .275f,
               .6f,
               {T(A, 0, 0, 1.0f), T(S, 0, 0, .165f), T(D, 0, 0, .075f), T(N, 0, 0, .1f)});
    tiersAlt(d, {T(A, 0, 0, 1.2f), T(S, 0, 0, .185f), T(D, 0, 0, .095f), T(N, 0, 0, .3f)});
    d.nKicks = 0;
    d.cycleAlt = .5f;
    put(d);

    d = W(Id::Scout,
          "scout",
          Slot::Primary,
          Bullet::B762,
          10,
          90,
          2750,
          75,
          .98f,
          3,
          8192,
          1.25f,
          2.0f,
          260);
    d.maxSpeedZoom = 220;
    tiers(d, {T(A, 0, .2f, 0), T(S, 170, .075f, 0), T(D, 0, 0, 0), T(N, 0, .007f, 0)});
    kicks(d, {K(N, 0, 2, 0, 0, 0, 0, 0, 0)});
    d.zoomLevels[0] = 40;
    d.zoomLevels[1] = 15;
    put(d);
    d = W(Id::AWP,
          "awp",
          Slot::Primary,
          Bullet::B338,
          10,
          30,
          4750,
          115,
          .99f,
          3,
          8192,
          1.45f,
          2.5f,
          210);
    d.maxSpeedZoom = 150;
    tiers(
        d,
        {T(A, 0, .85f, 0), T(S, 140, .25f, 0), T(S, 10, .1f, 0), T(D, 0, 0, 0), T(N, 0, .001f, 0)});
    kicks(d, {K(N, 0, 2, 0, 0, 0, 0, 0, 0)});
    d.zoomLevels[0] = 40;
    d.zoomLevels[1] = 10;
    put(d);
    d = W(Id::G3SG1,
          "g3sg1",
          Slot::Primary,
          Bullet::B762,
          20,
          90,
          5000,
          80,
          .98f,
          3,
          8192,
          .25f,
          3.5f,
          210);
    d.maxSpeedZoom = 150;
    d.acc = AccModel::SniperTime;
    d.accT = .3f;
    d.accOff = .55f;
    d.accCap = .98f;
    d.zoomLevels[0] = 40;
    d.zoomLevels[1] = 15;
    tiers(d, {T(A, 0, .45f, 0), T(S, 0, .15f, 0), T(D, 0, .035f, 0), T(N, 0, .055f, 0)});
    put(d);
    d = W(Id::SG550,
          "sg550",
          Slot::Primary,
          Bullet::B556,
          30,
          90,
          4200,
          70,
          .98f,
          2,
          8192,
          .25f,
          3.35f,
          210);
    d.maxSpeedZoom = 150;
    d.acc = AccModel::SniperTime;
    d.accInit = .9f;
    d.accT = .35f;
    d.accOff = .65f;
    d.accCap = .98f;
    d.zoomLevels[0] = 40;
    d.zoomLevels[1] = 15;
    tiers(d, {T(A, 0, 0, .45f), T(S, 0, .15f, 0), T(D, 0, 0, .04f), T(N, 0, 0, .05f)});
    put(d);

    d = W(Id::M3, "m3", Slot::Primary, Bullet::Buck, 8, 32, 1700, 20, 1, 0, 3000, .875f, .55f, 230);
    d.pellets = 9;
    d.cone = .0675f;
    put(d);
    d = W(Id::XM1014,
          "xm1014",
          Slot::Primary,
          Bullet::Buck,
          7,
          32,
          3000,
          20,
          1,
          0,
          3048,
          .25f,
          .55f,
          240);
    d.pellets = 6;
    d.cone = .0725f;
    d.automatic = true;
    put(d);

    d = W(Id::Knife, "knife", Slot::Knife, Bullet::None, 0, 0, 0, 15, 1, 0, 48, .4f, 0, 250);
    d.damageAlt = 65;
    put(d);
    d = W(
        Id::HEGrenade, "hegrenade", Slot::Grenade, Bullet::None, 0, 1, 300, 0, 1, 0, 0, 0, 0, 250);
    put(d);
    d = W(
        Id::Flashbang, "flashbang", Slot::Grenade, Bullet::None, 0, 2, 200, 0, 1, 0, 0, 0, 0, 250);
    put(d);
    d = W(Id::Smoke, "smokegrenade", Slot::Grenade, Bullet::None, 0, 1, 300, 0, 1, 0, 0, 0, 0, 250);
    put(d);
}
} // namespace

const WeaponDef &def(Id id) {
    init();
    return g_defs[int(id)];
}

const char *name(Id id) {
    init();
    return g_defs[int(id)].name ? g_defs[int(id)].name : "none";
}

Id idFromName(const char *n) {
    init();
    if (!std::strcmp(n, "mp5navy")) {
        n = "mp5";
    }
    if (!std::strcmp(n, "glock")) {
        n = "glock18";
    }
    if (!std::strcmp(n, "he") || !std::strcmp(n, "hegren")) {
        n = "hegrenade";
    }
    for (int i = 1; i < int(Id::Count); ++i) {
        if (g_defs[i].name && !std::strcmp(g_defs[i].name, n)) {
            return Id(i);
        }
    }
    return Id::None;
}

static Vec3 madd(const Vec3 &a, const Vec3 &b, float s) {
    return {a.x + b.x * s, a.y + b.y * s, a.z + b.z * s};
}

static float shared01(uint32_t &s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (s & 0xFFFFFF) / float(0x1000000);
}

float hitgroupMultiplier(int hg) {
    switch (hg) {
    case 1:
        return 4.f;
    case 3:
        return 1.25f;
    case 6:
    case 7:
        return .75f;
    default:
        return 1.f;
    }
}

Vec3 fireBullets3(const ShotEvent &s, const TraceFn &trace, const DamageFn &dmg) {
    int penPower = 0;
    float penDist = 0;
    switch (s.bullet) {
    case Bullet::B9mm:
        penPower = 21;
        penDist = 800;
        break;
    case Bullet::B45acp:
        penPower = 15;
        penDist = 500;
        break;
    case Bullet::B50ae:
        penPower = 30;
        penDist = 1000;
        break;
    case Bullet::B762:
        penPower = 39;
        penDist = 5000;
        break;
    case Bullet::B556:
        penPower = 35;
        penDist = 4000;
        break;
    case Bullet::B338:
        penPower = 45;
        penDist = 8000;
        break;
    case Bullet::B57:
        penPower = 30;
        penDist = 2000;
        break;
    case Bullet::B357sig:
        penPower = 25;
        penDist = 800;
        break;
    default:
        break;
    }
    uint32_t r = s.seed ? s.seed : 1;

    float x = (shared01(r) - .5f) + (shared01(r) - .5f),
          y = (shared01(r) - .5f) + (shared01(r) - .5f);
    Vec3 dir = madd(madd(s.forward, s.right, x * s.spread), s.up, y * s.spread);
    Vec3 src = s.origin;
    float dist = s.distance;
    Vec3 end = madd(src, dir, dist);
    int pen = s.penetration, curDmg = int(s.damage);
    float dmgMod = .5f;
    while (pen != 0) {
        TraceHit tr;
        bool hit = trace(src, end, tr);
        switch (tr.texture) {
        case 'M':
            penPower = int(penPower * .15f);
            dmgMod = .2f;
            break;
        case 'C':
            penPower = int(penPower * .25f);
            break;
        case 'G':
            penPower = int(penPower * .5f);
            dmgMod = .4f;
            break;
        case 'V':
            penPower = int(penPower * .5f);
            dmgMod = .45f;
            break;
        case 'T':
            penPower = int(penPower * .65f);
            dmgMod = .3f;
            break;
        case 'P':
            penPower = int(penPower * .4f);
            dmgMod = .45f;
            break;
        case 'W':
            dmgMod = .6f;
            break;
        default:
            break;
        }
        if (hit && tr.fraction != 1.f) {
            int penCur = pen;
            --pen;
            float curDist = tr.fraction * dist;
            curDmg = int(curDmg * std::pow(s.rangeMod, curDist / 500.f));
            if (curDist > penDist) {
                pen = 0;
            }
            if (tr.shield) {
                break;
            }
            float distMod;
            if (!tr.solidBsp || !pen) {
                penPower = 42;
                dmgMod = .75f;
                distMod = .75f;
            } else {
                distMod = .5f;
            }
            src = madd(tr.endPos, dir, float(penPower));
            dist = (dist - curDist) * distMod;
            end = madd(src, dir, dist);
            if (tr.entity >= 0) {
                dmg(tr.entity, float(curDmg), tr.hitgroup, penCur != s.penetration);
            }
            curDmg = int(curDmg * dmgMod);
        } else {
            pen = 0;
        }
    }
    return {x * s.spread, y * s.spread, 0};
}

void fireBuckshots(const ShotEvent &s, const TraceFn &trace, const DamageFn &dmg) {
    uint32_t r = s.seed ? s.seed : 1;
    for (int i = 0; i < s.pellets; ++i) {
        float x = (shared01(r) - .5f) + (shared01(r) - .5f),
              y = (shared01(r) - .5f) + (shared01(r) - .5f);
        Vec3 dir = madd(madd(s.forward, s.right, x * s.spread), s.up, y * s.spread);
        TraceHit tr;
        if (trace(s.origin, madd(s.origin, dir, s.distance), tr) && tr.fraction != 1.f &&
            tr.entity >= 0) {
            dmg(tr.entity, std::floor((1.f - tr.fraction) * s.damage), tr.hitgroup, false);
        }
    }
}

void resolve(const ShotEvent &s, const TraceFn &trace, const DamageFn &dmg) {
    if (s.pellets > 1) {
        fireBuckshots(s, trace, dmg);
    } else {
        fireBullets3(s, trace, dmg);
    }
}

static Vec3 angleVec(const Vec3 &a, int which) {
    const float d = 3.14159265f / 180.f, sp = std::sin(a.x * d), cp = std::cos(a.x * d),
                sy = std::sin(a.y * d), cy = std::cos(a.y * d);
    if (which == 0) {
        return {cp * cy, cp * sy, -sp};
    }
    if (which == 1) {
        return {sy, -cy, 0};
    }
    return {sp * cy, sp * sy, cp};
}

float Arsenal::rnd(float lo, float hi) {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return lo + (hi - lo) * ((rng_ & 0xFFFFFF) / float(0x1000000));
}

int Arsenal::rndi(int lo, int hi) {
    return lo + int(rnd(0, float(hi - lo + 1)));
}

void Arsenal::reset() {
    *this = Arsenal();
}

float Arsenal::baseAccuracy(Id id) const {
    return def(id).accInit;
}

void Arsenal::save() {
    if (cur_ == Id::None) {
        return;
    }
    State &s = st_[int(cur_)];
    s.acc = acc_;
    s.shots = shotsFired_;
    s.alt = altState_;
    s.lastFire = lastFire_;
}

void Arsenal::load(Id id) {
    cur_ = id;
    const State &s = st_[int(id)];
    acc_ = s.acc;
    shotsFired_ = s.shots;
    altState_ = s.alt;
    lastFire_ = s.lastFire;
}

bool Arsenal::give(Id id) {
    const WeaponDef &d = def(id);
    if (id == Id::None || id >= Id::Count) {
        return false;
    }

    if (d.slot == Slot::Primary || d.slot == Slot::Pistol) {
        for (int i = 1; i < int(Id::Count); ++i) {
            if (st_[i].owned && def(Id(i)).slot == d.slot && Id(i) != id) {
                st_[i] = State();
            }
        }
    }
    State &s = st_[int(id)];
    if (!s.owned) {
        s = State();
        s.owned = true;
        s.clip = d.clip;
        s.reserve = d.slot == Slot::Grenade ? 1 : d.reserveMax;
        s.acc = d.accInit;
    } else if (d.slot == Slot::Grenade) {
        s.reserve = std::min(d.reserveMax, s.reserve + 1);
    } else {
        s.reserve = d.reserveMax;
    }
    if (cur_ == Id::None || def(cur_).slot == d.slot || d.slot == Slot::Primary) {
        select(id);
    }
    return true;
}

Id Arsenal::inSlot(Slot sl) const {
    for (int i = 1; i < int(Id::Count); ++i) {
        if (st_[i].owned && def(Id(i)).slot == sl) {
            return Id(i);
        }
    }
    return Id::None;
}

bool Arsenal::addAmmo(Id id, int rounds) {
    if (!owns(id)) {
        return false;
    }
    State &s = st_[int(id)];
    const WeaponDef &d = def(id);
    if (s.reserve >= d.reserveMax) {
        return false;
    }
    s.reserve = std::min(d.reserveMax, s.reserve + rounds);
    return true;
}

bool Arsenal::remove(Id id, Slotted *out) {
    if (id == Id::None || id >= Id::Count || !st_[int(id)].owned) {
        return false;
    }
    if (out) {
        *out = {id, st_[int(id)].clip, st_[int(id)].reserve};
    }
    const bool held = id == cur_;
    st_[int(id)] = State();
    if (id == last_) {
        last_ = Id::None;
    }
    if (held) {
        cur_ = Id::None;
        inReload_ = false;
        shellReload_ = 0;
        burstAt_ = 0;
        burstShots_ = 0;
        fov_ = 90;
        resumeZoom_ = false;
        delayFire_ = false;
        Id next = inSlot(Slot::Pistol);
        if (next == Id::None) {
            next = inSlot(Slot::Primary);
        }
        if (next == Id::None) {
            next = inSlot(Slot::Knife);
        }
        if (next != Id::None) {
            select(next);
        }
    }
    return true;
}

void Arsenal::setAmmo(Id id, int clip, int reserve) {
    if (!owns(id)) {
        return;
    }
    State &s = st_[int(id)];
    const WeaponDef &d = def(id);
    s.clip = std::clamp(clip, 0, std::max(d.clip, clip));
    s.reserve = std::clamp(reserve, 0, std::max(d.reserveMax, reserve));
}

Arsenal::Slotted &Arsenal::slot(Id id) {
    view_ = {id, st_[int(id)].clip, st_[int(id)].reserve};
    return view_;
}

int Arsenal::clip() const {
    return cur_ == Id::None ? 0 : st_[int(cur_)].clip;
}

int Arsenal::reserve() const {
    return cur_ == Id::None ? 0 : st_[int(cur_)].reserve;
}

bool Arsenal::select(Id id) {
    if (id == Id::None || !st_[int(id)].owned) {
        return false;
    }
    if (id == cur_) {
        return true;
    }
    save();
    last_ = cur_;
    load(id);
    inReload_ = false;
    shellReload_ = 0;
    burstAt_ = 0;
    burstShots_ = 0;
    fov_ = 90;
    resumeZoom_ = false;
    delayFire_ = false;
    nextAttackAll_ = now_ + .75;
    nextPrimary_ = nextSecondary_ = now_ + .75;
    idleAt_ = now_ + 1.5;
    shotsFired_ = 0;
    acc_ = def(id).accInit;
    return true;
}

void Arsenal::selectSlot(int slot) {
    for (int i = 1; i < int(Id::Count); ++i) {
        if (st_[i].owned && int(def(Id(i)).slot) == slot) {
            if (slot == 4 && Id(i) == cur_) {
                continue;
            }
            if (select(Id(i))) {
                return;
            }
        }
    }
}

float Arsenal::maxSpeed() const {
    if (cur_ == Id::None) {
        return 250;
    }
    const WeaponDef &d = def(cur_);
    return fov_ != 90 ? d.maxSpeedZoom : d.maxSpeed;
}

bool Arsenal::condHolds(Cond c, float arg) const {
    switch (c) {
    case Cond::Air:
        return !in_.onGround;
    case Cond::SpeedGt:
        return in_.speed2D > arg;
    case Cond::Duck:
        return in_.ducking;
    default:
        return true;
    }
}

ShotEvent Arsenal::makeShot(float spread, int pellets, bool pistol) const {
    const WeaponDef &d = def(cur_);
    Vec3 ang = {in_.viewAngles.x + punch_.x, in_.viewAngles.y + punch_.y, 0};
    ShotEvent s{};
    s.id = cur_;
    s.pellets = pellets;
    s.spread = spread;
    s.bullet = d.bullet;
    s.pistol = pistol;
    s.silenced = (cur_ == Id::M4A1 || cur_ == Id::USP) && altState_;
    s.damage = (altState_ && (cur_ == Id::M4A1 || cur_ == Id::USP || cur_ == Id::Famas))
                   ? d.damageAlt
                   : d.damage;
    s.rangeMod = (altState_ && cur_ == Id::M4A1) ? d.rangeModAlt : d.rangeMod;
    s.penetration = d.penetration;
    s.distance = d.distance;
    s.origin = in_.eye;
    s.forward = angleVec(ang, 0);
    s.right = angleVec(ang, 1);
    s.up = angleVec(ang, 2);
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    s.seed = rng_ ? rng_ : 1;
    return s;
}

void Arsenal::applyKick() {
    const WeaponDef &d = def(cur_);
    for (int i = 0; i < d.nKicks; ++i) {
        if (condHolds(d.kicks[i].cond, d.kicks[i].arg)) {
            kickBack(d.kicks[i]);
            return;
        }
    }
}

void Arsenal::kickBack(const KickRule &k) {
    float up = k.up0, lat = k.lat0;
    if (shotsFired_ > 1) {
        up += shotsFired_ * k.upMod;
        lat += shotsFired_ * k.latMod;
    }
    if (k.upMax == 0) {
        punch_.x -= up;
    } else if (punch_.x > -k.upMax) {
        punch_.x = std::max(punch_.x - up, -k.upMax);
    }
    if (k.latMax == 0) {
        punch_.y += lat * (direction_ * 2 - 1);
    } else if (std::fabs(punch_.y) < k.latMax) {
        punch_.y = direction_ == 1 ? std::min(punch_.y + lat, k.latMax)
                                   : std::max(punch_.y - lat, -k.latMax);
    }
    if (k.dirChange > 0 && rndi(0, k.dirChange) == 0) {
        direction_ = !direction_;
    }
}

void Arsenal::zoomCycle(Events &ev) {
    const WeaponDef &d = def(cur_);
    int lv[4] = {90, d.zoomLevels[0], d.zoomLevels[1], d.zoomLevels[2]};
    int n = 1;
    while (n < 4 && lv[n]) {
        ++n;
    }
    int i = 0;
    for (int k = 0; k < n; ++k) {
        if (lv[k] == fov_) {
            i = k;
        }
    }
    fov_ = lv[(i + 1) % n];
    ev.sfx.push_back(Sfx::Zoom);
}

bool Arsenal::defaultReload(Events &ev) {
    State &s = st_[int(cur_)];
    const WeaponDef &d = def(cur_);
    if (s.reserve <= 0 || s.clip >= d.clip || d.clip == 0) {
        return false;
    }
    nextAttackAll_ = now_ + d.reload;
    idleAt_ = now_ + d.reload + .5;
    inReload_ = true;
    ev.animReload = true;
    ev.sfx.push_back(Sfx::ReloadStart);
    if (fov_ != 90 && (cur_ == Id::AUG || cur_ == Id::SG552 || cur_ == Id::Famas)) {
        fov_ = 90;
    }
    if (cur_ == Id::Scout || cur_ == Id::AWP || cur_ == Id::G3SG1 || cur_ == Id::SG550) {
        if (fov_ != 90) {
            lastZoom_ = fov_;
            fov_ = 90;
            resumeZoom_ = true;
        }
    }
    return true;
}

void Arsenal::doReload(Events &ev, bool) {
    const WeaponDef &d = def(cur_);
    State &s = st_[int(cur_)];
    if (cur_ == Id::M3 || cur_ == Id::XM1014) {
        if (s.reserve <= 0 || s.clip == d.clip) {
            return;
        }
        if (nextPrimary_ > now_) {
            return;
        }
        const float startDelay = cur_ == Id::M3 ? .45f : .3f;
        if (shellReload_ == 0) {
            shellReload_ = 1;
            nextAttackAll_ = idleAt_ = nextPrimary_ = nextSecondary_ = now_ + startDelay;
            ev.animReload = true;
            ev.sfx.push_back(Sfx::ReloadStart);
            return;
        }
        if (shellReload_ == 1) {
            if (idleAt_ > now_) {
                return;
            }
            shellReload_ = 2;
            idleAt_ = shellAt_ = now_ + .55;
            ev.sfx.push_back(Sfx::ShellInsert);
            return;
        }
        s.clip++;
        s.reserve--;
        shellReload_ = 1;
        return;
    }
    if (defaultReload(ev)) {
        shotsFired_ = 0;
        delayFire_ = false;
        switch (d.acc) {
        case AccModel::Cubic:
        case AccModel::Square:
            acc_ = (cur_ == Id::AUG || cur_ == Id::MAC10 || cur_ == Id::Famas) ? 0.f : d.accInit;
            break;
        case AccModel::PistolTime:
            acc_ = d.accInit;
            break;
        case AccModel::SniperTime:
            acc_ = cur_ == Id::G3SG1 ? .2f : d.accInit;
            break;
        default:
            break;
        }
        if (cur_ == Id::MP5N || cur_ == Id::UMP45) {
            acc_ = 0;
        }
    }
}

void Arsenal::fire(float spread, float cycle, Events &ev, bool) {
    State &s = st_[int(cur_)];
    const WeaponDef &d = def(cur_);
    const bool isPistolModel = d.acc == AccModel::PistolTime;
    float cyc = cycle;

    if (isPistolModel) {
        if (cur_ == Id::Glock18 && altState_) {
        } else {
            if (++shotsFired_ > 1) {
                return;
            }
            if (cur_ == Id::Glock18) {
                cyc -= .05f;
            }
        }
        if (lastFire_ != 0.0) {
            acc_ -= (d.accT - float(now_ - lastFire_)) * d.accM;
            if (acc_ > d.accInit) {
                acc_ = d.accInit;
            } else if (acc_ < d.accMin) {
                acc_ = d.accMin;
            }
        } else {
            acc_ = d.accInit;
        }
        lastFire_ = now_;
    } else {
        delayFire_ = true;
        switch (d.acc) {
        case AccModel::Cubic:
            ++shotsFired_;
            acc_ = float(shotsFired_ * shotsFired_ * shotsFired_) / d.accDiv + d.accOff;
            if (acc_ > d.accCap) {
                acc_ = d.accCap;
            }
            break;
        case AccModel::Square:
            ++shotsFired_;
            acc_ = float(shotsFired_ * shotsFired_) / d.accDiv + d.accOff;
            if (acc_ > d.accCap) {
                acc_ = d.accCap;
            }
            break;
        case AccModel::SniperTime:
            acc_ = lastFire_ ? float(now_ - lastFire_) * d.accT + d.accOff : .98f;
            if (acc_ > d.accCap) {
                acc_ = d.accCap;
            }
            lastFire_ = now_;
            break;
        default:
            break;
        }
    }
    if (cur_ == Id::Famas && !altState_) {
        spread += .01f;
    }
    if (cur_ == Id::G3SG1) {
        spread = (1.f - acc_) * (spread + (fov_ == 90 ? .025f : 0.f));
    }

    if (s.clip <= 0) {
        if (fireOnEmpty_) {
            ev.sfx.push_back(Sfx::Empty);
            nextPrimary_ = now_ + .2;
        }
        return;
    }
    --s.clip;
    ShotEvent shot = makeShot(spread, 1, isPistolModel);
    ev.shots.push_back(shot);
    ev.animFire = true;
    ev.sfx.push_back(shot.silenced ? Sfx::FireSilenced : Sfx::Fire);
    if (cur_ == Id::Scout || cur_ == Id::AWP) {
        if (fov_ != 90) {
            lastZoom_ = fov_;
            fov_ = 90;
            resumeZoom_ = true;
        }
    }
    nextPrimary_ = nextSecondary_ = now_ + cyc;
    idleAt_ = now_ + (isPistolModel ? 2.5 : 1.9);
    if (cur_ == Id::G3SG1 || cur_ == Id::SG550) {
        direction_ = 1;
        kickBack(
            {Cond::Always, 0, rnd(.75f, 1.75f) + punch_.x * .25f, rnd(-.75f, .75f), 0, 0, 0, 0, 0});
    } else {
        applyKick();
    }

    if (cur_ == Id::Glock18 && altState_) {
        burstShots_ = 1;
        burstAt_ = now_ + .1;
    }
    if (cur_ == Id::Famas && altState_) {
        burstShots_ = 1;
        burstAt_ = now_ + .05;
        burstSpread_ = spread;
        nextPrimary_ = nextSecondary_ = now_ + .55;
    }
}

void Arsenal::primary(Events &ev) {
    State &s = st_[int(cur_)];
    const WeaponDef &d = def(cur_);
    if (cur_ == Id::Knife) {
        ShotEvent shot = makeShot(0.f, 1, false);
        shot.damage = now_ - lastFire_ > .8 ? 20.f : 15.f;
        shot.distance = 48.f;
        lastFire_ = now_;
        nextPrimary_ = now_ + .4;
        nextSecondary_ = now_ + .5;
        idleAt_ = now_ + 2;
        ev.shots.push_back(shot);
        ev.animFire = true;
        ev.sfx.push_back(Sfx::Fire);
        return;
    }
    if (d.slot == Slot::Grenade || d.clip == 0) {
        return;
    }
    if (cur_ == Id::M3 || cur_ == Id::XM1014) {
        if (s.clip <= 0) {
            shellReload_ = 0;
            doReload(ev);
            if (!s.clip) {
                ev.sfx.push_back(Sfx::Empty);
            }
            nextPrimary_ = now_ + 1;
            return;
        }
        --s.clip;
        shellReload_ = 0;
        ShotEvent shot = makeShot(d.cone, d.pellets, false);
        ev.shots.push_back(shot);
        ev.animFire = true;
        ev.sfx.push_back(Sfx::Fire);
        nextPrimary_ = now_ + d.cycle;
        nextSecondary_ = now_ + (cur_ == Id::M3 ? .875 : .25);
        idleAt_ = s.clip ? now_ + 2.5 : now_ + .875;
        pumpAt_ = now_ + (cur_ == Id::M3 ? .5 : .125);
        inReload_ = false;
        const bool g = in_.onGround;
        punch_.x -= cur_ == Id::M3 ? float(g ? rndi(4, 6) : rndi(8, 11))
                                   : float(g ? rndi(3, 5) : rndi(7, 10));
        return;
    }
    const Tier *tt = altState_ && d.nTiersAlt ? d.tiersAlt : d.tiers;
    const int nt = altState_ && d.nTiersAlt ? d.nTiersAlt : d.nTiers;
    float spread = 0;
    for (int i = 0; i < nt; ++i) {
        if (condHolds(tt[i].cond, tt[i].arg)) {
            const Tier &t = tt[i];
            if (d.acc == AccModel::PistolTime || (cur_ == Id::SG550)) {
                spread = t.base + t.mul * (1.f - acc_);
            } else if (cur_ == Id::G3SG1) {
                spread = t.base;
            } else {
                spread = t.base + t.mul * acc_;
            }
            if (tt[i].cond == Cond::SpeedGt) {
                spread *= kMovingSpreadScale;
            }
            break;
        }
    }
    float cycle = d.cycle;
    if ((cur_ == Id::AUG || cur_ == Id::SG552) && fov_ != 90) {
        cycle = d.cycleAlt;
    }
    if (cur_ == Id::Glock18 && altState_) {
        cycle = d.cycleAlt;
    }
    fire(spread, cycle, ev);
}

void Arsenal::nadeHeld(Events &ev) {
    if (!in_.attack) {
        nadeNeedRelease_ = false;
    }
    if (nadePhase_ != NadePhase::None || now_ < nextAttackAll_) {
        return;
    }
    State &s = st_[int(cur_)];
    if (in_.attack && !nadeNeedRelease_ && now_ >= nextPrimary_ && s.reserve > 0) {
        --s.reserve;
        nadePhase_ = NadePhase::Pin;
        nadeId_ = cur_;
        pinAt_ = now_;
        nadeReady_ = now_ + kNadePinTime;
        ev.animFire = true;
        ev.sfx.push_back(Sfx::PinPull);
        idleAt_ = now_ + 20;
        return;
    }
    if (!in_.attack && idleAt_ <= now_) {
        idleAt_ = now_ + 20;
        ev.animIdle = true;
    }
}

void Arsenal::nadeTick(Events &ev) {
    if (nadePhase_ == NadePhase::None) {
        return;
    }
    if (nadePhase_ == NadePhase::Pin) {
        const bool fuseOut = now_ - pinAt_ >= nadeFuse(nadeId_);
        const bool release = (!in_.attack || cur_ != nadeId_) && now_ >= nadeReady_;
        if (!release && !(fuseOut && now_ >= nadeReady_)) {
            return;
        }
        ThrowEvent t{};
        t.id = nadeId_;
        t.born = pinAt_;
        t.drop = !release;
        t.origin = in_.eye;
        t.forward = angleVec({in_.viewAngles.x, in_.viewAngles.y, 0}, 0);
        ev.throws.push_back(t);
        if (release && cur_ == nadeId_) {
            ev.animThrow = true;
        }
        ev.sfx.push_back(Sfx::Throw);
        nadePhase_ = NadePhase::Throwing;
        nadeEnd_ = now_ + kNadeThrowWait;
        nadeNeedRelease_ = in_.attack;
        nextPrimary_ = nextSecondary_ = nadeEnd_;
        return;
    }
    if (now_ < nadeEnd_) {
        return;
    }
    nadePhase_ = NadePhase::None;
    const Id id = nadeId_;
    nadeId_ = Id::None;
    if (!owns(id)) {
        return;
    }
    if (st_[int(id)].reserve > 0) {
        if (cur_ == id) {
            nextAttackAll_ = nextPrimary_ = nextSecondary_ = now_ + .75;
            idleAt_ = now_ + 1.5;
            ev.animDeploy = true;
            ev.sfx.push_back(Sfx::Deploy);
        }
        return;
    }
    Id next = Id::None;
    for (Id g : {Id::HEGrenade, Id::Flashbang, Id::Smoke}) {
        if (g != id && owns(g) && st_[int(g)].reserve > 0) {
            next = g;
            break;
        }
    }
    if (next == Id::None) {
        next = inSlot(Slot::Primary);
    }
    if (next == Id::None) {
        next = inSlot(Slot::Pistol);
    }
    if (next == Id::None) {
        next = inSlot(Slot::Knife);
    }
    const bool held = cur_ == id;
    if (held && next != Id::None) {
        select(next);
        ev.animDeploy = true;
        ev.sfx.push_back(Sfx::Deploy);
    }
    remove(id);
}

float Arsenal::currentSpread() const {
    if (cur_ == Id::None) {
        return 0.f;
    }
    const WeaponDef &d = def(cur_);
    if (d.slot == Slot::Knife || d.slot == Slot::Grenade) {
        return 0.f;
    }
    if (cur_ == Id::M3 || cur_ == Id::XM1014) {
        return d.cone;
    }
    const bool useAlt = altState_ && d.nTiersAlt;
    const Tier *tt = useAlt ? d.tiersAlt : d.tiers;
    const int nt = useAlt ? d.nTiersAlt : d.nTiers;
    float spread = 0;
    for (int i = 0; i < nt; ++i) {
        if (condHolds(tt[i].cond, tt[i].arg)) {
            const Tier &t = tt[i];
            if (d.acc == AccModel::PistolTime || cur_ == Id::SG550) {
                spread = t.base + t.mul * (1.f - acc_);
            } else if (cur_ == Id::G3SG1) {
                spread = t.base;
            } else {
                spread = t.base + t.mul * acc_;
            }
            if (t.cond == Cond::SpeedGt) {
                spread *= kMovingSpreadScale;
            }
            break;
        }
    }
    if (cur_ == Id::Famas && !altState_) {
        spread += .01f;
    }
    if (cur_ == Id::G3SG1) {
        spread = (1.f - acc_) * (spread + (fov_ == 90 ? .025f : 0.f));
    }
    return spread;
}

void Arsenal::toggleAlt(double now, Events &ev) {
    now_ = now;
    if (cur_ == Id::None) {
        return;
    }
    switch (cur_) {
    case Id::AUG:
    case Id::SG552:
        if (nextSecondary_ <= now_) {
            fov_ = fov_ == 90 ? 55 : 90;
            nextSecondary_ = now_ + .3;
            ev.sfx.push_back(Sfx::Zoom);
        }
        break;
    case Id::Scout:
    case Id::AWP:
    case Id::G3SG1:
    case Id::SG550:
        if (nextSecondary_ <= now_) {
            zoomCycle(ev);
            nextSecondary_ = now_ + (cur_ == Id::AWP || cur_ == Id::Scout ? .3 : .3);
        }
        break;
    case Id::M4A1:
    case Id::USP:
        altState_ = !altState_;
        ev.animSilencer = true;
        ev.sfx.push_back(Sfx::SilencerToggle);
        nextSecondary_ = idleAt_ = now_ + (cur_ == Id::M4A1 ? 2.0 : 3.13);
        nextPrimary_ = now_ + (cur_ == Id::M4A1 ? 2.0 : 3.13);
        break;
    case Id::Glock18:
    case Id::Famas:
        altState_ = !altState_;
        ev.sfx.push_back(Sfx::ModeToggle);
        nextSecondary_ = now_ + .3;
        break;
    case Id::Knife:
        if (nextSecondary_ <= now_ && nextPrimary_ <= now_) {
            ShotEvent shot = makeShot(0.f, 1, false);
            shot.damage = def(cur_).damageAlt;
            shot.distance = 32.f;
            nextPrimary_ = nextSecondary_ = now_ + 1.1;
            idleAt_ = now_ + 2;
            ev.shots.push_back(shot);
            ev.animStab = true;
            ev.sfx.push_back(Sfx::Fire);
        }
        break;
    default:
        break;
    }
}

void Arsenal::decayPunch(float dt) {
    float len = std::sqrt(punch_.x * punch_.x + punch_.y * punch_.y + punch_.z * punch_.z);
    if (len <= 0.f) {
        return;
    }
    float nl = std::max(len - (10.f + len * .5f) * dt, 0.f), k = nl / len;
    punch_.x *= k;
    punch_.y *= k;
    punch_.z *= k;
}

void Arsenal::update(double now, const PlayerInput &in, Events &ev) {
    const float dt = lastUpdate_ ? float(now - lastUpdate_) : 0.f;
    lastUpdate_ = now;
    now_ = now;
    in_ = in;
    decayPunch(dt);
    nadeTick(ev);
    if (cur_ == Id::None) {
        return;
    }
    State &s = st_[int(cur_)];
    const WeaponDef &d = def(cur_);
    if (d.slot == Slot::Grenade) {
        nadeHeld(ev);
        return;
    }

    if (burstAt_ != 0 && now_ >= burstAt_) {
        if (--s.clip < 0) {
            s.clip = 0;
            burstAt_ = 0;
            burstShots_ = 0;
        } else {
            const bool glock = cur_ == Id::Glock18;
            ShotEvent shot = makeShot(glock ? .05f : burstSpread_, 1, glock);
            shot.damage = d.damage;
            shot.rangeMod = glock ? .9f : .96f;
            shot.penetration = glock ? 1 : 2;
            ev.shots.push_back(shot);
            ev.animFire = true;
            ev.sfx.push_back(Sfx::Fire);
            if (++burstShots_ != 3) {
                burstAt_ = now_ + .1;
            } else {
                burstAt_ = 0;
                burstShots_ = 0;
            }
        }
    }
    if (resumeZoom_ && !inReload_ && nextPrimary_ <= now_ && nextAttackAll_ <= now_) {
        fov_ = lastZoom_;
        resumeZoom_ = false;
    }
    if (!in.attack) {
    }

    if (inReload_ && nextAttackAll_ <= now_) {
        int j = std::min(d.clip - s.clip, s.reserve);
        s.clip += j;
        s.reserve -= j;
        inReload_ = false;
    }
    if (now_ < nextAttackAll_) {
        return;
    }

    if (cur_ == Id::M3 || cur_ == Id::XM1014) {
        if (pumpAt_ && pumpAt_ < now_) {
            pumpAt_ = 0;
            ev.sfx.push_back(Sfx::Pump);
        }
        if (shellReload_ == 2 && now_ >= shellAt_) {
            doReload(ev);
        }
        if (idleAt_ < now_ && !(in.attack && s.clip > 0)) {
            if (s.clip == 0 && shellReload_ == 0 && s.reserve) {
                doReload(ev);
            } else if (shellReload_ == 1) {
                if (s.clip != d.clip && s.reserve) {
                    doReload(ev);
                } else {
                    shellReload_ = 0;
                    idleAt_ = now_ + 1.5;
                    ev.animIdle = true;
                }
            }
        }
        if (in.attack && s.clip > 0 && now_ >= nextPrimary_ && shellReload_ != 0 &&
            shellReload_ != 2) {
            shellReload_ = 0;
        }
    }

    const bool canSecondary = in.attack2 && now_ >= nextSecondary_;
    if (canSecondary) {
        toggleAlt(now_, ev);
        return;
    }
    if (in.attack && now_ >= nextPrimary_ && !(shellReload_ == 2)) {
        fireOnEmpty_ = s.clip == 0;
        primary(ev);
        return;
    }
    if (in.reload && !inReload_ && nextPrimary_ < now_ && burstAt_ == 0) {
        doReload(ev);
        return;
    }
    if (!in.attack && !in.attack2) {
        if (delayFire_) {
            delayFire_ = false;
            if (shotsFired_ > 15) {
                shotsFired_ = 15;
            }
            decreaseShots_ = now_ + .4;
        }
        fireOnEmpty_ = false;
        if (d.acc == AccModel::PistolTime) {
            shotsFired_ = 0;
        } else if (shotsFired_ > 0 && decreaseShots_ < now_) {
            decreaseShots_ = now_ + .0225;
            --shotsFired_;
            if (shotsFired_ == 0 && d.acc != AccModel::SniperTime) {
                acc_ = d.accInit;
            }
        }
        if (!s.clip && s.reserve && nextPrimary_ < now_ && d.clip && cur_ != Id::M3 &&
            cur_ != Id::XM1014) {
            doReload(ev);
            return;
        }
        if (idleAt_ <= now_ && s.clip != -1) {
            idleAt_ = now_ + 20;
            ev.animIdle = true;
        }
    }
}

} // namespace cs
