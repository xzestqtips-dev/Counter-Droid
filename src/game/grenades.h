#pragma once

#include "game/pm_world.h"
#include "game/weapons.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace nade {

// CS 1.6: speed = (90 - pitch) * 6, capped at 750 (pitch is negative when looking up)
inline float throwSpeedFor(const float fwd[3]) {
    const float fz = std::max(-1.f, std::min(1.f, fwd[2]));
    return std::min((90.f + std::asin(fz) * 57.29578f) * 6.f, 750.f);
}

constexpr float kUnit = 14.2f;
constexpr float kHull = 3.f;
constexpr float kGravity = 522.f;
constexpr float kThrowSpeed = 640.f;
constexpr float kSpinPerUnit = 6.f / kUnit;
constexpr float kWallKeep = 0.7f, kFloorKeep = 0.5f;
constexpr float kFloorFriction = 6.f;
constexpr float kRestSpeed = 10.f;
constexpr float kStepMs = 5.f;
constexpr int kMaxNades = 16;

constexpr float kBlastDamage = 100.f;
constexpr float kBlastRadius = 350.f;
constexpr float kKnockScale = 0.6f;
constexpr float kKnockMax = 1500.f;
constexpr double kMirrorGrace = 2.0;

constexpr float kFlashRange = 70.f * kUnit;
constexpr float kFlashClose = 10.f * kUnit;

constexpr double kSmokeLife = 25.0, kSmokeGrow = 1.5, kSmokeFade = 4.0;
constexpr float kSmokeRadius = 200.f;

struct Grenade {
    float pos[3] = {0, 0, 0}, vel[3] = {0, 0, 0};
    float pitch = 0, yaw = 0;
    double born = 0;
    int floorT = 0;
    bool rest = false;
    float impact = 0;
    int owner = -1;
    cs::Id id = cs::Id::HEGrenade;
    unsigned uid = 0;
    bool mirror = false;
};

struct Blast {
    float pos[3];
    int owner;
    cs::Id id;
    unsigned uid = 0;
    bool mirror = false;
};

void step(const PmWorld& w, Grenade& g, float ms);

struct World {
    std::vector<Grenade> nades;
    double last = -1;
    float accum = 0;

    void throwNade(const PmWorld& w, const float eye[3], const float forward[3], float speed,
                   double born, int owner, cs::Id id, unsigned uid = 0, bool mirror = false,
                   float catchUpMs = 0.f);
    void update(const PmWorld& w, double now, std::vector<Blast>& out);
    bool take(unsigned uid, Grenade& out);

    void clear() {
        nades.clear();
        last = -1;
        accum = 0;
    }
};

struct BlastHit {
    bool hit = false;
    float dir[3] = {0, 0, 1};
    float dist = 0, damage = 0;
};

BlastHit blastOnBody(const float blast[3], const float body[3]);

void blastImpulse(const BlastHit& h, float out[3]);

struct FlashResult {
    float hold = 0, total = 0;

    bool hit() const { return total > 0.f; }
};

FlashResult flashExposure(const float flash[3], const float eye[3], float yaw, float pitch,
                          bool seen);

struct SmokeCloud {
    float pos[3];
    double born;
    int owner;
    double nextPuff = 0;
};

struct Smoke {
    std::vector<SmokeCloud> clouds;
    double now = 0;
    void add(const float pos[3], double born, int owner = -1);
    void update(double nowS);

    void clear() { clouds.clear(); }

    static float radiusAt(double age);
    static float density(double age);
    bool blocks(const float a[3], const float b[3]) const;
    float thicknessAt(const float p[3]) const;
};

} // namespace nade
