#pragma once

#include "game/weapons.h"

struct WeaponDrop {
    cs::Id id = cs::Id::None;
    int clip = 0, reserve = 0;
    float pos[3] = {0, 0, 0};
    float vel[3] = {0, 0, 0};
    float yaw = 0, spin = 0;
    float pitch = 0;
    bool thrown = false;
    bool c4 = false;
    bool resting = false;
    bool noMagnet = false;
    bool byPlayer = false;
    unsigned uid = 0;
    double born = 0, pickupAt = 0;
};

namespace drops {
constexpr int kMax = 24;
constexpr float kLife = 90.f;
constexpr float kHalfXY = 5.f, kHalfZ = 2.f;
constexpr float kPickupRange = 44.f;
constexpr float kAutoRange = 110.f;
constexpr float kKillRange = 260.f;
constexpr float kPickupZ = 64.f;
} // namespace drops
