#pragma once
// Weapons lying on the ground: dropped by a dying player / bot (primary, else pistol) or thrown with the pause menu's Drop button / G.
// Pure data; Game owns the list, steps the physics (Game::updateEffects) and handles picking them up (Game::tick).
#include "game/weapons.h"

struct WeaponDrop {
    cs::Id id = cs::Id::None;
    int clip = 0, reserve = 0;          // the ammo the weapon had when it was dropped, handed to whoever picks it up
    float pos[3] = {0, 0, 0};           // centre of the pickup box (kDropHalf above the floor when resting)
    float vel[3] = {0, 0, 0};
    float yaw = 0, spin = 0;            // degrees; spin (deg/s) dies out when it lands
    float pitch = 0;                    // tumble (degrees), only used by thrown grenades
    bool thrown = false;                // a grenade in flight (game/grenades.h): drawn around its centre and tumbling, never picked up
    bool resting = false;
    bool noMagnet = false;              // thrown / swapped out by you: never auto-grabbed from a distance
    bool byPlayer = false;              // left by someone you killed: auto-grabbed from further away while you have no primary
    unsigned uid = 0;                   // multiplayer: the same weapon on every device (0 = offline)
    double born = 0, pickupAt = 0;      // game time; nobody can grab it before pickupAt (so you do not re-take what you just threw)
};

namespace drops {
constexpr int kMax = 24;                // oldest is removed past this
constexpr float kLife = 90.f;           // seconds on the floor (Classic clears them at the next round)
constexpr float kHalfXY = 5.f, kHalfZ = 2.f;
constexpr float kPickupRange = 44.f;    // horizontal reach (units)
constexpr float kAutoRange = 110.f;     // close to a primary while empty-handed (no primary): picked up without stepping on it
constexpr float kKillRange = 260.f;     // same, for the weapon of a player you just killed
constexpr float kPickupZ = 64.f;        // vertical reach from the player's hull centre
}
