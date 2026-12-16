#pragma once
// CS 1.6 weapon logic, ported from ReGameDLL_CS (regamedll/dlls/wpn_shared/*.cpp, weapons.cpp, cbase.cpp) and the
// cs16-client prediction code. Engine independent: no entities, no sound, no rendering. The game feeds in player
// state + buttons every tick and reads back events (shots to resolve, anim triggers, sounds) and view punch.
//
// What is ported 1:1: damage, range modifier, penetration, bullet distance, cycle times, reload times, clip/ammo limits,
// max speed (incl. zoom), accuracy models (cubic/square/pistol/sniper), per-state spread tiers, KickBack recoil,
// shots-fired decay, zoom levels, silencer/burst toggles, Glock/Famas bursts, shotgun shell-by-shell reload,
// FireBullets3 (gaussian spread, wall penetration, distance falloff) and the buckshot pellet fan.
// Grenade hold / throw state machine: ported from CS-Droid (tick_grenade). Not ported yet: shields, C4, scenario/bot hooks.
#include <cstdint>
#include <functional>
#include <vector>

namespace cs {

struct Vec3 { float x = 0, y = 0, z = 0; };

enum class Bullet { None, B9mm, B45acp, B50ae, B762, B556, B338, B57, B357sig, Buck };
enum class Id { None, P228, Glock18, Scout, XM1014, MAC10, AUG, Elite, FiveSeven, UMP45, SG550, Galil, Famas, USP, AWP,
                MP5N, M249, M3, M4A1, TMP, G3SG1, Deagle, SG552, AK47, P90, Knife, HEGrenade, Flashbang, Smoke, Count };
enum class Slot { Primary = 1, Pistol = 2, Knife = 3, Grenade = 4 };
enum class Cond { Air, SpeedGt, Duck, Always };                        // evaluated in order, first match wins
enum class AccModel { Fixed, Cubic, Square, PistolTime, SniperTime };

struct Tier { Cond cond; float arg, base, mul; };                       // Accum: base + mul*acc, Pistol/Sniper: mul*(1-acc)
struct KickRule { Cond cond; float arg, up0, lat0, upMod, latMod, upMax, latMax; int dirChange; };

struct WeaponDef {
    Id id; const char* name; Slot slot; Bullet bullet;
    int clip, reserveMax, price;
    float damage, damageAlt;          // damageAlt: silenced M4A1/USP, burst Famas
    float rangeMod, rangeModAlt;
    int penetration; float distance;
    float cycle, cycleAlt;            // alt: zoomed AUG/SG552
    float reload, maxSpeed, maxSpeedZoom;
    bool automatic;
    AccModel acc; float accInit, accDiv, accOff, accCap, accT, accM, accMin;  // see weapons.cpp for each model's formula
    Tier tiers[5]; int nTiers; Tier tiersAlt[5]; int nTiersAlt;  // Alt = silenced / burst
    KickRule kicks[4]; int nKicks;
    int pellets; float cone;          // shotguns
    int zoomLevels[3];                // fov steps after 90, 0 = unused
};

const WeaponDef& def(Id id);
const char* name(Id id);
Id idFromName(const char* n);         // "ak47", "m4a1", "mp5" ...

// ---- inputs / outputs -------------------------------------------------------------------------------------------
struct PlayerInput {
    bool onGround = true, ducking = false;
    float speed2D = 0;                // |velocity.xy|
    bool attack = false, attack2 = false, reload = false;
    Vec3 viewAngles;                  // GoldSrc convention: pitch + = down
    Vec3 eye;                         // gun position
};

struct ShotEvent {                    // one resolved trigger pull (a shotgun blast is one event with pellets > 1)
    Id id; int pellets; float spread; float damage; float rangeMod; int penetration; float distance; Bullet bullet;
    bool pistol; Vec3 origin, forward, right, up; uint32_t seed; bool silenced;
};
enum class Sfx { Fire, FireSilenced, Empty, ReloadStart, Deploy, Zoom, SilencerToggle, ModeToggle, ShellInsert, Pump, PinPull, Throw };

// ---- grenades (CS-Droid CombatState::tick_grenade): press = pull the pin (fuse starts), release = throw, hold too long = it goes off in your hand ----
// Spread while running (the speed > 140 tier) is multiplied by this: 1.0 = stock CS 1.6, lower = easier to hit while moving on a phone.
constexpr float kMovingSpreadScale = 0.6f;
constexpr double kNadePinTime = 0.8;       // the pullpin clip (32 frames @ 41 fps): the throw waits for it
constexpr double kNadeThrowWait = 0.6;     // after the throw, until the next grenade / weapon comes up (CS-Droid: 325 ms, longer here for the HD throw clip)
inline double nadeFuse(Id id) { return id == Id::HEGrenade ? 2.0 : 1.5; }   // seconds from the pin: HE 2.0, flash / smoke 1.5 (CS-Droid nade_fuse_ms)
struct ThrowEvent {                        // a grenade leaves the hand
    Id id; Vec3 origin, forward; double born; bool drop;   // born = when the pin came out (the fuse runs from there); drop = fuse ran out in the hand: falls at your feet
};
struct Events {
    std::vector<ShotEvent> shots; std::vector<Sfx> sfx; std::vector<ThrowEvent> throws;
    bool animFire = false, animReload = false, animDeploy = false, animIdle = false, animSilencer = false, animStab = false, animThrow = false;
    void clear() { shots.clear(); sfx.clear(); throws.clear(); animFire = animReload = animDeploy = animIdle = animSilencer = animStab = animThrow = false; }
};

// ---- hitscan (FireBullets3 / buckshot) -----------------------------------------------------------------------------
struct TraceHit { float fraction = 1; Vec3 endPos; Vec3 normal; int entity = -1; int hitgroup = 0; bool solidBsp = true; char texture = 'C'; bool shield = false; };
using TraceFn = std::function<bool(const Vec3& from, const Vec3& to, TraceHit& out)>;   // true if something was hit
using DamageFn = std::function<void(int entity, float damage, int hitgroup, bool penetrated)>;
// Returns the spread offsets actually applied (what the original returns for the fire event).
float hitgroupMultiplier(int hitgroup);      // CS: head x4, stomach x1.25, legs x0.75, rest x1 (applied by the victim, not by the shot)
Vec3 fireBullets3(const ShotEvent& s, const TraceFn& trace, const DamageFn& dmg);
void fireBuckshots(const ShotEvent& s, const TraceFn& trace, const DamageFn& dmg);
void resolve(const ShotEvent& s, const TraceFn& trace, const DamageFn& dmg);   // picks the right one

// ---- the per-player weapon state machine ---------------------------------------------------------------------------
class Arsenal {
public:
    struct Slotted { Id id = Id::None; int clip = 0; int reserve = 0; };
    void reset();                                      // empty hands
    bool give(Id id);                                  // adds weapon + full clip + default reserve (replaces same slot like CS buy)
    bool owns(Id id) const { return id != Id::None && st_[int(id)].owned; }
    Id inSlot(Slot s) const;                           // owned weapon in that slot (None if empty; first grenade for Grenade)
    bool addAmmo(Id id, int rounds);                   // reserve += rounds (capped at reserveMax); grenades: count += rounds
    // Takes an owned weapon out of the inventory (its clip / reserve go to *out). If it was in your hands the pistol, else the knife, is pulled out.
    bool remove(Id id, Slotted* out = nullptr);
    void setAmmo(Id id, int clip, int reserve);        // overwrite the ammo of an owned weapon (picking a dropped one up)
    int count(Id id) const { return id == Id::None ? 0 : st_[int(id)].reserve; }
    bool select(Id id);                                // deploy (blocked while reloading is fine, cancels it like CS)
    void selectSlot(int slot);                         // 1 primary, 2 pistol, 3 knife (cycles inside grenade slot 4)
    void update(double now, const PlayerInput& in, Events& ev);   // call once per tick
    void toggleAlt(double now, Events& ev);            // = +attack2 handled by update; exposed for UI buttons

    Id current() const { return cur_; }
    int clip() const; int reserve() const;
    int clip(Id id) const { return id == Id::None ? 0 : st_[int(id)].clip; }   // ammo of any owned weapon, held or not
    int fov() const { return fov_; }                   // 90 default
    float maxSpeed() const;
    bool reloading() const { return inReload_; }
    bool canAttack() const { return now_ >= nextPrimary_ && now_ >= nextSecondary_; }   // swing / stab cooldown is over
    bool silenced() const { return altState_ && (cur_ == Id::M4A1 || cur_ == Id::USP); }
    bool burst() const { return altState_ && (cur_ == Id::Glock18 || cur_ == Id::Famas); }
    float accuracy() const { return acc_; }
    float currentSpread() const;                       // spread the next shot would use right now (0 for knife / grenades)
    int shotsFired() const { return shotsFired_; }
    Vec3 punch() const { return punch_; }              // view punch to add to the view angles (degrees, pitch - = up)
    void setSeed(uint32_t s) { rng_ = s ? s : 1; }
    Slotted& slot(Id id);                              // direct access to owned weapon state
    bool nadeBusy() const { return nadePhase_ != NadePhase::None; }   // pin pulled or throwing

private:
    struct State { bool owned = false; int clip = 0, reserve = 0; float acc = 0; int shots = 0; bool alt = false; double lastFire = 0; };
    State st_[int(Id::Count)];
    Id cur_ = Id::None, last_ = Id::None;
    // current weapon working state (mirrors CBasePlayerWeapon members)
    double nextPrimary_ = 0, nextSecondary_ = 0, nextAttackAll_ = 0, idleAt_ = 0, decreaseShots_ = 0, pumpAt_ = 0;
    double burstAt_ = 0; int burstShots_ = 0; float burstSpread_ = 0;
    int shotsFired_ = 0; float acc_ = 0; bool altState_ = false; double lastFire_ = 0;
    bool inReload_ = false, delayFire_ = false, fireOnEmpty_ = false; int shellReload_ = 0; double shellAt_ = 0;
    int fov_ = 90, lastZoom_ = 90; bool resumeZoom_ = false;
    int direction_ = 0; Vec3 punch_;
    mutable uint32_t rng_ = 0x9E3779B9u;   // mutable: makeShot() draws each shot's spread seed from it
    double now_ = 0; PlayerInput in_;
    Slotted view_;

    // grenade state machine (CS-Droid GST_NONE / GST_INHAND / GST_THROWING)
    enum class NadePhase { None, Pin, Throwing };
    NadePhase nadePhase_ = NadePhase::None; Id nadeId_ = Id::None; double pinAt_ = 0, nadeReady_ = 0, nadeEnd_ = 0; bool nadeNeedRelease_ = false;   // after a throw the next pin needs a fresh press
    void nadeHeld(Events& ev);                         // grenade in hands, nothing pulled: attack pulls the pin
    void nadeTick(Events& ev);                         // pin pulled / throwing: release, fuse, next grenade
    void save(); void load(Id id);
    float rnd(float lo, float hi); int rndi(int lo, int hi);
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

}  // namespace cs
