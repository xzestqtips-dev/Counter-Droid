#pragma once
#include <string>
#include <vector>
#include "game/pm_world.h"
#include "platform/input.h"

// Wraps GoldSrc's pm_shared (PM_Init / PM_Move) with the engine callbacks it needs.
class PmGlue {
public:
    PmGlue();
    ~PmGlue();
    void init(PmWorld* world, const float* spawn);
    void step(const UserCmd& cmd, float dt);      // one PM_Move
    void setOrigin(float x, float y, float z);
    void addVelocity(const float dv[3]);          // an outside push (blast knockback); lifts you off the ground when it is upward, like the engine does
    void setActorId(int id);                      // which ActorBox is this player (its own hull never blocks it)
    void setMaxSpeed(float v);                    // weapon-dependent run speed (pm.maxspeed / clientmaxspeed)
    // Movement rules the server normally sends. physinfo keys read by pm_shared: slj ("1" = super long jump: duck-jump while moving).
    // Autohop: holding jump jumps again on landing (CS 1.6 has none, so it is off by default; bunnyhopping by timing the key works either way).
    void setPhysinfo(const char* key, const char* value);
    void setAutoBhop(bool on);
    bool autoBhop() const;
    // Sounds pm_shared asked for during step(): footsteps (surface-dependent), jump, landing, ladder, water. Positions are the caller's (this actor's origin).
    struct Sound { std::string name; float volume = 1.f, attenuation = 0.8f; int pitch = 100; };
    std::vector<Sound> takeSounds();
    const float* origin() const;
    const float* velocity() const;
    bool onGround() const;
    int waterLevel() const;                       // 0 dry, 1 feet, 2 waist, 3 eyes under (map "water" volumes)
    bool ducking() const;
    float viewHeight() const;
private:
    struct Impl; Impl* p_;
};
