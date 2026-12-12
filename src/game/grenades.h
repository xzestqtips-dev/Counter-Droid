#pragma once
// Grenades: flight, bounce, fuse, blast, flash and smoke. Ported from CS-Droid (src/grenades.{h,cpp}, src/smoke.h); that code works in
// cube units on a grid map, here everything is in GoldSrc units (CS-Droid: 1 cube = 14.2 units) and the world is PmWorld's triangle soup.
// Engine independent (no SDL, no rendering): Game owns a World + a Smoke, throws from Arsenal's ThrowEvents, and applies the results.
//
// What carries over unchanged: the 5 ms physics step, gravity, floor friction, the bounce losses (walls keep 70% of the speed, floor / ceiling
// 50%), the tumble (6 degrees per cube travelled), fuse times, the head start of the throw, the blast falloff, the flash exposure model
// (facing x distance), and the smoke cloud (grows, stays thick, thins out; bots cannot see through the thick part).
// Different on purpose: the blast uses CS 1.6's numbers (100 damage, 350 units) and is blocked by walls; the bounce reflects about the real
// surface normal instead of the grid axes.
#include "game/pm_world.h"
#include "game/weapons.h"
#include <vector>

namespace nade {

constexpr float kUnit = 14.2f;                      // GoldSrc units per CS-Droid cube
constexpr float kHull = 3.f;                        // half size of the grenade's collision box
constexpr float kGravity = 522.f;                   // units/s^2   (CS-Droid: 0.5 * 9.81 / 4 per ms^2, in cube units)
constexpr float kThrowSpeed = 640.f;                // units/s     (CS-Droid NADE_THROW_SPEED 1.5 * 30 cubes/s)
constexpr float kSpinPerUnit = 6.f / kUnit;         // degrees of tumble per unit travelled (CS-Droid ROTSPEED)
constexpr float kWallKeep = 0.7f, kFloorKeep = 0.5f; // speed kept after a wall / floor bounce
constexpr float kFloorFriction = 6.f;               // CS-Droid friction on the floor (per step: (f - 1) / f with f = friction * 20 / ms)
constexpr float kRestSpeed = 10.f;                  // slower than this on the floor: lies still
constexpr float kStepMs = 5.f;                      // fixed physics step (PHYS_FRAME_MS)
constexpr int kMaxNades = 16;

constexpr float kBlastDamage = 100.f;               // HE at the centre (CS 1.6)
constexpr float kBlastRadius = 350.f;               // damage falls off linearly to 0 here (CS 1.6: radius = 3.5 x damage)
constexpr float kKnockScale = 0.6f;                 // blast knockback: GoldSrc DamageForce (damage * 5 units/s, max 1000) times this. Tuning knob: 0 = no knockback
constexpr float kKnockMax = 1000.f;                 // the engine's cap on DamageForce
constexpr double kMirrorGrace = 2.0;                // a grenade thrown by another player waits for his "it went off" message; if it never comes it goes off this long after its fuse

constexpr float kFlashRange = 45.f * kUnit;         // further than this nobody is blinded (FLASH_RANGE)
constexpr float kFlashClose = 10.f * kUnit;         // inside this the distance does not weaken the flash

constexpr double kSmokeLife = 18.0, kSmokeGrow = 1.5, kSmokeFade = 4.0;   // CS 1.6: about 18 s
constexpr float kSmokeRadius = 140.f;                                      // units (CS-Droid: "about 140 units radius")

struct Grenade {
    float pos[3] = {0, 0, 0}, vel[3] = {0, 0, 0};
    float pitch = 0, yaw = 0;                       // tumble, degrees
    double born = 0;                                // when the pin came out: the fuse runs from here
    int floorT = 0;                                 // > 0: touched the floor within the last steps
    bool rest = false;
    float impact = 0;                               // hardest hit since Game last read it (speed into the surface), for the bounce sound
    int owner = -1;                                 // actor id of the thrower (kActorPlayer = 0)
    cs::Id id = cs::Id::HEGrenade;
    unsigned uid = 0;                               // network id (0 = not announced): the thrower's "it went off" message names it
    bool mirror = false;                            // thrown by a player on another device: he decides when and where it goes off, we only show it flying
};

struct Blast { float pos[3]; int owner; cs::Id id; unsigned uid = 0; bool mirror = false; };

// One physics step of `ms` milliseconds (the World uses kStepMs).
void step(const PmWorld& w, Grenade& g, float ms);

struct World {
    std::vector<Grenade> nades;
    double last = -1;
    float accum = 0;                                // ms not simulated yet

    // `eye` + `forward`: where it leaves the hand; `speed` 0 = dropped (fuse ran out in the hand).
    // `catchUpMs`: simulate this much extra flight at once (a grenade that was thrown on another device that long ago).
    void throwNade(const PmWorld& w, const float eye[3], const float forward[3], float speed, double born, int owner, cs::Id id,
                   unsigned uid = 0, bool mirror = false, float catchUpMs = 0.f);
    void update(const PmWorld& w, double now, std::vector<Blast>& out);   // moves everything, returns the grenades whose fuse ran out
    bool take(unsigned uid, Grenade& out);          // removes the grenade with this network id (false: none, e.g. a new round cleared it)
    void clear() { nades.clear(); last = -1; accum = 0; }
};

// ---- HE ----
struct BlastHit { bool hit = false; float dir[3] = {0, 0, 1}; float dist = 0, damage = 0; };
// `body` = centre of the victim. Linear falloff: kBlastDamage at the centre, 0 at kBlastRadius.
BlastHit blastOnBody(const float blast[3], const float body[3]);
// Knockback of a blast hit: GoldSrc's DamageForce (damage x 5, capped) along the line blast -> body, scaled by kKnockScale. `out` = velocity to add.
// Uses the damage before armor, like the engine does. All zero when the blast missed.
void blastImpulse(const BlastHit& h, float out[3]);

// ---- flashbang ----
// CS 1.6 style: you must see the flash; looking at it blinds longest, being far away or looking away shortens it.
// hold = seconds of full white, total = seconds until the screen is clear again.
struct FlashResult { float hold = 0, total = 0; bool hit() const { return total > 0.f; } };
// yaw / pitch in GoldSrc degrees (pitch + = down); `seen` = clear line between the flash and the eye.
FlashResult flashExposure(const float flash[3], const float eye[3], float yaw, float pitch, bool seen);

// ---- smoke ----
// A cloud is a sphere that grows for a moment, stays thick for most of its life and thins out at the end.
struct SmokeCloud { float pos[3]; double born; int owner; double nextPuff = 0; };   // nextPuff: the renderer-side emitter's clock (Game::updateEffects)
struct Smoke {
    std::vector<SmokeCloud> clouds;
    double now = 0;
    void add(const float pos[3], double born, int owner = -1);
    void update(double nowS);                       // drops the clouds that are over
    void clear() { clouds.clear(); }
    static float radiusAt(double age);
    static float density(double age);               // 1 thick .. 0 gone
    bool blocks(const float a[3], const float b[3]) const;   // does the line a -> b pass through the thick part of a cloud? (thin smoke < 40% does not block)
    float thicknessAt(const float p[3]) const;      // 0 clear .. 1 inside the thick part (screen tint)
};

}  // namespace nade
