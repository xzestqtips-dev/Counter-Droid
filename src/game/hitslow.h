#pragma once
#include "game/weapons.h"

// CS 1.6 hit reaction (from ReGameDLL_CS CBasePlayer::TakeDamage / PreThink).
//
// Small flinch  : velocity modifier 0.5
// Large flinch  : only standing, not a leg hit, and a rifle/sniper/Deagle/M3:
//                 if speed < 300 -> 170 knockback away from the attacker + modifier 0.65
//                 (at speed >= 300 nothing happens, same as the original)
// Recovery      : while on the ground, every 10 ms (100 fps) the modifier gains +0.01
//                 and the velocity is multiplied by it until it reaches 1.0.
namespace cs {

constexpr float kHitSlowSmall = 0.5f;
constexpr float kHitSlowLarge = 0.65f;
constexpr float kHitKnockback = 170.f;
constexpr float kHitKnockbackMaxSpeed = 300.f;

inline bool largeFlinch(bool ducking, int hitgroup, Id w) {
    if (ducking || hitgroup == 6 || hitgroup == 7) {
        return false;
    }
    switch (w) {
    case Id::Scout:
    case Id::AUG:
    case Id::SG550:
    case Id::Galil:
    case Id::Famas:
    case Id::AWP:
    case Id::M3:
    case Id::M4A1:
    case Id::G3SG1:
    case Id::Deagle:
    case Id::SG552:
    case Id::AK47: return true;
    default: return false;
    }
}

inline bool causesFlinch(Id w) {
    return w != Id::HEGrenade && w != Id::Flashbang && w != Id::Smoke && w != Id::None;
}

struct HitSlow {
    float mod = 1.f;
    float acc = 0.f;

    void reset() { mod = 1.f, acc = 0.f; }
    void hit(float m) { mod = m, acc = 0.f; }

    // Returns the factor to multiply the horizontal velocity with for this frame.
    float step(float dt, bool onGround) {
        if (mod >= 1.f) {
            return 1.f;
        }
        float k = 1.f;
        acc += dt;
        while (acc >= 0.01f) {
            acc -= 0.01f;
            if (onGround && mod < 1.f) {
                mod += 0.01f;
                if (mod > 1.f) {
                    mod = 1.f;
                }
                k *= mod;
            }
        }
        return k;
    }
};

} // namespace cs
