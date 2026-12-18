#pragma once
// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).

#include <cstdint>
#include <functional>
#include <vector>

namespace cs {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

enum class Bullet { None, B9mm, B45acp, B50ae, B762, B556, B338, B57, B357sig, Buck };
enum class Id {
    None,
    P228,
    Glock18,
    Scout,
    XM1014,
    MAC10,
    AUG,
    Elite,
    FiveSeven,
    UMP45,
    SG550,
    Galil,
    Famas,
    USP,
    AWP,
    MP5N,
    M249,
    M3,
    M4A1,
    TMP,
    G3SG1,
    Deagle,
    SG552,
    AK47,
    P90,
    Knife,
    HEGrenade,
    Flashbang,
    Smoke,
    Count
};
enum class Slot { Primary = 1, Pistol = 2, Knife = 3, Grenade = 4 };
enum class Cond { Air, SpeedGt, Duck, Always };
enum class AccModel { Fixed, Cubic, Square, PistolTime, SniperTime };

struct Tier {
    Cond cond;
    float arg, base, mul;
};

struct KickRule {
    Cond cond;
    float arg, up0, lat0, upMod, latMod, upMax, latMax;
    int dirChange;
};

struct WeaponDef {
    Id id;
    const char* name;
    Slot slot;
    Bullet bullet;
    int clip, reserveMax, price;
    float damage, damageAlt;
    float rangeMod, rangeModAlt;
    int penetration;
    float distance;
    float cycle, cycleAlt;
    float reload, maxSpeed, maxSpeedZoom;
    bool automatic;
    AccModel acc;
    float accInit, accDiv, accOff, accCap, accT, accM, accMin;
    Tier tiers[5];
    int nTiers;
    Tier tiersAlt[5];
    int nTiersAlt;
    KickRule kicks[4];
    int nKicks;
    int pellets;
    float cone;
    int zoomLevels[3];
};

const WeaponDef& def(Id id);
const char* name(Id id);
Id idFromName(const char* n);

struct PlayerInput {
    bool onGround = true, ducking = false;
    float speed2D = 0;
    bool attack = false, attack2 = false, reload = false;
    Vec3 viewAngles;
    Vec3 eye;
};

struct ShotEvent {
    Id id;
    int pellets;
    float spread;
    float damage;
    float rangeMod;
    int penetration;
    float distance;
    Bullet bullet;
    bool pistol;
    Vec3 origin, forward, right, up;
    uint32_t seed;
    bool silenced;
};
enum class Sfx {
    Fire,
    FireSilenced,
    Empty,
    ReloadStart,
    Deploy,
    Zoom,
    SilencerToggle,
    ModeToggle,
    ShellInsert,
    Pump,
    PinPull,
    Throw
};

constexpr float kMovingSpreadScale = 0.6f;
constexpr double kNadePinTime = 0.8;
constexpr double kNadeThrowWait = 0.6;

inline double nadeFuse(Id id) {
    return id == Id::HEGrenade ? 2.0 : 1.5;
}

struct ThrowEvent {
    Id id;
    Vec3 origin, forward;
    double born;
    bool drop;
};

struct Events {
    std::vector<ShotEvent> shots;
    std::vector<Sfx> sfx;
    std::vector<ThrowEvent> throws;
    bool animFire = false, animReload = false, animDeploy = false, animIdle = false,
         animSilencer = false, animStab = false, animThrow = false;

    void clear() {
        shots.clear();
        sfx.clear();
        throws.clear();
        animFire = animReload = animDeploy = animIdle = animSilencer = animStab = animThrow = false;
    }
};

// DamageFn entity id for a breakable brush: kBrushEntity - brushIndex (always <= -1000).
constexpr int kBrushEntity = -1000;

struct TraceHit {
    float fraction = 1;
    Vec3 endPos;
    Vec3 normal;
    int entity = -1;
    int brush = -1; // breakable brush hit (index into the map's brush list), when entity < 0
    int hitgroup = 0;
    bool solidBsp = true;
    char texture = 'C';
    bool shield = false;
};

using TraceFn = std::function<bool(const Vec3& from, const Vec3& to, TraceHit& out)>;
using DamageFn = std::function<void(int entity, float damage, int hitgroup, bool penetrated)>;

float hitgroupMultiplier(int hitgroup);
Vec3 fireBullets3(const ShotEvent& s, const TraceFn& trace, const DamageFn& dmg);
void fireBuckshots(const ShotEvent& s, const TraceFn& trace, const DamageFn& dmg);
void resolve(const ShotEvent& s, const TraceFn& trace, const DamageFn& dmg);

class Arsenal {
public:
    struct Slotted {
        Id id = Id::None;
        int clip = 0;
        int reserve = 0;
    };

    void reset();
    bool give(Id id);

    bool owns(Id id) const { return id != Id::None && st_[int(id)].owned; }

    Id inSlot(Slot s) const;
    bool addAmmo(Id id, int rounds);

    bool remove(Id id, Slotted* out = nullptr);
    void setAmmo(Id id, int clip, int reserve);

    int count(Id id) const { return id == Id::None ? 0 : st_[int(id)].reserve; }

    bool select(Id id);
    void selectSlot(int slot);
    void update(double now, const PlayerInput& in, Events& ev);
    void toggleAlt(double now, Events& ev);

    Id current() const { return cur_; }

    int clip() const;
    int reserve() const;

    int clip(Id id) const { return id == Id::None ? 0 : st_[int(id)].clip; }

    int fov() const { return fov_; }

    float maxSpeed() const;

    bool reloading() const { return inReload_; }

    bool canAttack() const { return now_ >= nextPrimary_ && now_ >= nextSecondary_; }

    bool silenced() const { return altState_ && (cur_ == Id::M4A1 || cur_ == Id::USP); }

    bool burst() const { return altState_ && (cur_ == Id::Glock18 || cur_ == Id::Famas); }

    float accuracy() const { return acc_; }

    float currentSpread() const;

    int shotsFired() const { return shotsFired_; }

    Vec3 punch() const { return punch_; }

    void setSeed(uint32_t s) { rng_ = s ? s : 1; }

    Slotted& slot(Id id);

    bool nadeBusy() const { return nadePhase_ != NadePhase::None; }

private:
    struct State {
        bool owned = false;
        int clip = 0, reserve = 0;
        float acc = 0;
        int shots = 0;
        bool alt = false;
        double lastFire = 0;
    };

    State st_[int(Id::Count)];
    Id cur_ = Id::None, last_ = Id::None;

    double nextPrimary_ = 0, nextSecondary_ = 0, nextAttackAll_ = 0, idleAt_ = 0,
           decreaseShots_ = 0, pumpAt_ = 0;
    double burstAt_ = 0;
    int burstShots_ = 0;
    float burstSpread_ = 0;
    int shotsFired_ = 0;
    float acc_ = 0;
    bool altState_ = false;
    double lastFire_ = 0;
    bool inReload_ = false, delayFire_ = false, fireOnEmpty_ = false;
    int shellReload_ = 0;
    double shellAt_ = 0;
    int fov_ = 90, lastZoom_ = 90;
    bool resumeZoom_ = false;
    int direction_ = 0;
    Vec3 punch_;
    mutable uint32_t rng_ = 0x9E3779B9u;
    double now_ = 0;
    PlayerInput in_;
    Slotted view_;

    enum class NadePhase { None, Pin, Throwing };
    NadePhase nadePhase_ = NadePhase::None;
    Id nadeId_ = Id::None;
    double pinAt_ = 0, nadeReady_ = 0, nadeEnd_ = 0;
    bool nadeNeedRelease_ = false;
    void nadeHeld(Events& ev);
    void nadeTick(Events& ev);
    void save();
    void load(Id id);
    float rnd(float lo, float hi);
    int rndi(int lo, int hi);
    bool condHolds(Cond c, float arg) const;
    void primary(Events& ev);
    void fire(float spread, float cycle, Events& ev, bool burstFollowUp = false);
    void kickBack(const KickRule& k);
    void applyKick();
    void doReload(Events& ev, bool shotgunStep = false);
    bool defaultReload(Events& ev);
    void zoomCycle(Events& ev);
    float baseAccuracy(Id id) const;
    ShotEvent makeShot(float spread, int pellets, bool pistol) const;
    void decay(double now);
    void decayPunch(float dt);
    double lastUpdate_ = 0;
};

} // namespace cs
