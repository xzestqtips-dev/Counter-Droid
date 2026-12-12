#pragma once
// Ejected shell casings ("brass"): the client-side temp entities cs16-client spawns with EV_EjectBrass.
// Pure simulation (no SDL, no rendering): spawn with eject(), step with update(), draw from casings().
//   - launch velocity = EV_GetDefaultShellInfo: player velocity + right*50..70 + up*100..150 + forward*25
//   - R_TempModel flags: collide with the world, gravity, spin (random +-256 deg/s per axis), fade out, 2.5 s life
// The bounce/rest response is an approximation of the engine's tempent code (tuned constants below).
#include <functional>
#include <vector>
#include "game/weapons.h"

namespace brass {

enum class Shell { None, Pistol, Rifle, Big, Shotgun };

Shell shellFor(cs::Id id);                 // which casing a weapon throws (None for knife/grenades)
float shellRadius(Shell s);                // half thickness in world units (rest height above the floor)
float shellScale(Shell s);                 // model scale (the shotgun hull is rshell scaled up when shotgunshell.mdl is missing)

constexpr float kGravity   = 800.f;        // sv_gravity
constexpr float kLife      = 2.5f;         // R_TempModel life
constexpr float kFade      = 0.6f;         // alpha ramps down over the last kFade seconds (FTENT_FADEOUT)
constexpr float kRestitution = 0.45f;      // speed kept along the surface normal per bounce
constexpr float kFriction  = 0.70f;        // speed kept along the surface per bounce
constexpr float kSoundSpeed = 45.f;        // impact speed above which a bounce makes noise
constexpr int   kMax       = 64;

struct Hit { float fraction = 1.f, endpos[3] = {}, normal[3] = {}; };
using TraceFn = std::function<bool(const float from[3], const float to[3], Hit& out)>;   // true on hit (point trace)

struct Casing {
    Shell type = Shell::None;
    float pos[3] = {}, vel[3] = {}, ang[3] = {}, avel[3] = {};   // ang: pitch, yaw, roll in degrees (GoldSrc convention)
    float age = 0;
    bool resting = false;
    float alpha() const;                                          // 1 -> 0 over the last kFade seconds of life
};

struct Bounce { float pos[3]; float speed; Shell type; };        // hook for the bounce sounds (pl_shell1..3 / sshell1..3)

class Sim {
public:
    void setSeed(uint32_t s) { rng_ = s ? s : 1u; }
    // port: world position of the ejection port; fwd/right/up: the view's basis (cl_viewangles, no punch); yaw: view yaw.
    void eject(Shell type, const float port[3], const float playerVel[3], const float fwd[3], const float right[3],
               const float up[3], float yaw);
    void spawn(Shell type, const float pos[3], const float vel[3], float yaw);   // raw spawn (tests)
    void update(float dt, const TraceFn& trace);
    void clear() { c_.clear(); bounces_.clear(); }
    const std::vector<Casing>& casings() const { return c_; }
    std::vector<Bounce> takeBounces() { std::vector<Bounce> b; b.swap(bounces_); return b; }
private:
    float rnd(float lo, float hi) { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return lo + (hi - lo) * (rng_ & 0xFFFFFFu) / float(0x1000000); }
    void step(Casing& c, float h, const TraceFn& trace);
    std::vector<Casing> c_;
    std::vector<Bounce> bounces_;
    uint32_t rng_ = 0xB1A55u;
};

} // namespace brass
