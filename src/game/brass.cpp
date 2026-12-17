#include "game/brass.h"
#include <algorithm>
#include <cmath>

namespace brass {

Shell shellFor(cs::Id id) {
    using I = cs::Id;
    switch (id) {
    case I::USP:
    case I::Glock18:
    case I::P228:
    case I::Deagle:
    case I::FiveSeven:
    case I::Elite:
    case I::MAC10:
    case I::TMP:
    case I::MP5N:
    case I::UMP45:
        return Shell::Pistol;
    case I::AK47:
    case I::M4A1:
    case I::Famas:
    case I::Galil:
    case I::AUG:
    case I::SG552:
    case I::SG550:
    case I::P90:
    case I::M249:
        return Shell::Rifle;
    case I::AWP:
    case I::Scout:
    case I::G3SG1:
        return Shell::Big;
    case I::M3:
    case I::XM1014:
        return Shell::Shotgun;
    default:
        return Shell::None;
    }
}

float shellRadius(Shell s) {
    switch (s) {
    case Shell::Pistol:
        return 0.20f;
    case Shell::Rifle:
        return 0.24f;
    case Shell::Big:
        return 0.72f;
    case Shell::Shotgun:
        return 0.38f;
    default:
        return 0.f;
    }
}

float shellScale(Shell s) {
    return s == Shell::Shotgun ? 1.6f : 1.f;
}

float Casing::alpha() const {
    const float left = kLife - age;
    return left >= kFade ? 1.f : std::max(0.f, left / kFade);
}

void Sim::spawn(Shell type, const float pos[3], const float vel[3], float yaw) {
    if (type == Shell::None) {
        return;
    }
    if ((int)c_.size() >= kMax) {
        c_.erase(c_.begin());
    }
    Casing c;
    c.type = type;
    for (int i = 0; i < 3; ++i) {
        c.pos[i] = pos[i];
        c.vel[i] = vel[i];
        c.avel[i] = rnd(-256.f, 256.f);
    }
    c.ang[0] = 0;
    c.ang[1] = yaw;
    c.ang[2] = 0;
    c_.push_back(c);
}

void Sim::eject(Shell type,
                const float port[3],
                const float pv[3],
                const float f[3],
                const float r[3],
                const float u[3],
                float yaw) {
    const float fR = rnd(50.f, 70.f), fU = rnd(100.f, 150.f);
    float v[3];
    for (int i = 0; i < 3; ++i) {
        v[i] = pv[i] + r[i] * fR + u[i] * fU + f[i] * 25.f;
    }
    spawn(type, port, v, yaw);
}

void Sim::step(Casing &c, float h, const TraceFn &trace) {
    c.vel[2] -= kGravity * h;
    for (int i = 0; i < 3; ++i) {
        c.ang[i] += c.avel[i] * h;
    }
    float to[3] = {c.pos[0] + c.vel[0] * h, c.pos[1] + c.vel[1] * h, c.pos[2] + c.vel[2] * h};
    Hit hit;
    if (!trace(c.pos, to, hit) || hit.fraction >= 1.f) {
        for (int i = 0; i < 3; ++i) {
            c.pos[i] = to[i];
        }
        return;
    }
    float n[3] = {hit.normal[0], hit.normal[1], hit.normal[2]};
    const float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (nl < 0.5f) {
        c.age = kLife;
        return;
    }
    for (float &x : n) {
        x /= nl;
    }
    for (int i = 0; i < 3; ++i) {
        c.pos[i] = hit.endpos[i] + n[i] * 0.05f;
    }
    const float vn = c.vel[0] * n[0] + c.vel[1] * n[1] + c.vel[2] * n[2];
    if (vn >= 0.f) {
        return;
    }
    if (-vn > kSoundSpeed) {
        bounces_.push_back({{c.pos[0], c.pos[1], c.pos[2]}, -vn, c.type});
    }
    for (int i = 0; i < 3; ++i) {
        const float tang = c.vel[i] - vn * n[i];
        c.vel[i] = tang * kFriction - vn * n[i] * kRestitution;
        c.avel[i] *= 0.6f;
    }
    const float sp = std::sqrt(c.vel[0] * c.vel[0] + c.vel[1] * c.vel[1] + c.vel[2] * c.vel[2]);
    if (n[2] > 0.7f && sp < 30.f) {
        for (int i = 0; i < 3; ++i) {
            c.vel[i] = 0;
            c.avel[i] = 0;
        }
        c.ang[0] = 0;
        const float lift = shellRadius(c.type);
        for (int i = 0; i < 3; ++i) {
            c.pos[i] += n[i] * lift;
        }
        c.resting = true;
    }
}

void Sim::update(float dt, const TraceFn &trace) {
    if (dt <= 0.f) {
        return;
    }
    dt = std::min(dt, 0.1f);
    for (Casing &c : c_) {
        c.age += dt;
        if (c.resting) {
            continue;
        }
        for (float left = dt; left > 0.f && !c.resting && c.age < kLife;) {
            const float h = std::min(left, 0.01f);
            step(c, h, trace);
            left -= h;
        }
    }
    c_.erase(std::remove_if(c_.begin(), c_.end(), [](const Casing &c) { return c.age >= kLife; }),
             c_.end());
}

} // namespace brass
