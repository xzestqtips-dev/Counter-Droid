#pragma once
// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).

#include <functional>
#include <vector>
#include "game/weapons.h"

namespace brass {

enum class Shell { None, Pistol, Rifle, Big, Shotgun };

Shell shellFor(cs::Id id);
float shellRadius(Shell s);
float shellScale(Shell s);

constexpr float kGravity = 800.f;
constexpr float kLife = 2.5f;
constexpr float kFade = 0.6f;
constexpr float kRestitution = 0.45f;
constexpr float kFriction = 0.70f;
constexpr float kSoundSpeed = 45.f;
constexpr int kMax = 64;

struct Hit {
    float fraction = 1.f, endpos[3] = {}, normal[3] = {};
};

using TraceFn = std::function<bool(const float from[3], const float to[3], Hit &out)>;

struct Casing {
    Shell type = Shell::None;
    float pos[3] = {}, vel[3] = {}, ang[3] = {}, avel[3] = {};
    float age = 0;
    bool resting = false;
    float alpha() const;
};

struct Bounce {
    float pos[3];
    float speed;
    Shell type;
};

class Sim {
public:
    void setSeed(uint32_t s) {
        rng_ = s ? s : 1u;
    }

    void eject(Shell type,
               const float port[3],
               const float playerVel[3],
               const float fwd[3],
               const float right[3],
               const float up[3],
               float yaw);
    void spawn(Shell type, const float pos[3], const float vel[3], float yaw);
    void update(float dt, const TraceFn &trace);

    void clear() {
        c_.clear();
        bounces_.clear();
    }

    const std::vector<Casing> &casings() const {
        return c_;
    }

    std::vector<Bounce> takeBounces() {
        std::vector<Bounce> b;
        b.swap(bounces_);
        return b;
    }

private:
    float rnd(float lo, float hi) {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return lo + (hi - lo) * (rng_ & 0xFFFFFFu) / float(0x1000000);
    }

    void step(Casing &c, float h, const TraceFn &trace);
    std::vector<Casing> c_;
    std::vector<Bounce> bounces_;
    uint32_t rng_ = 0xB1A55u;
};

} // namespace brass
