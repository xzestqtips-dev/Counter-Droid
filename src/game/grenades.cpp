#include "game/grenades.h"
#include <algorithm>
#include <cmath>

namespace nade {

namespace {
inline float dot3(const float *a, const float *b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
} // namespace

void step(const PmWorld &w, Grenade &g, float ms) {
    if (g.rest) {
        return;
    }
    const float dt = ms / 1000.f;
    if (g.floorT > 0) {
        const float fps = std::max(kFloorFriction * 20.f / ms, 1.f), k = (fps - 1.f) / fps;
        for (int i = 0; i < 3; ++i) {
            g.vel[i] *= k;
        }
    }
    g.vel[2] -= kGravity * dt;
    const float mn[3] = {-kHull, -kHull, -kHull}, mx[3] = {kHull, kHull, kHull};
    const float to[3] = {
        g.pos[0] + g.vel[0] * dt, g.pos[1] + g.vel[1] * dt, g.pos[2] + g.vel[2] * dt};
    const SweepResult r = sweepWorld(w, g.pos, to, mn, mx);
    if (r.startsolid) {
        g.vel[0] = g.vel[1] = g.vel[2] = 0.f;
        g.rest = true;
        return;
    }
    const float d[3] = {r.endpos[0] - g.pos[0], r.endpos[1] - g.pos[1], r.endpos[2] - g.pos[2]};
    const float moved = std::sqrt(dot3(d, d));
    for (int i = 0; i < 3; ++i) {
        g.pos[i] = r.endpos[i];
    }
    g.pitch = std::fmod(g.pitch + kSpinPerUnit * moved, 360.f);
    g.yaw = std::fmod(g.yaw + kSpinPerUnit * moved, 360.f);
    if (r.hit && r.fraction < 1.f) {
        const float vn = dot3(g.vel, r.normal);
        if (vn < 0.f) {
            g.impact = std::max(g.impact, -vn);
            const bool flat = std::fabs(r.normal[2]) > 0.7f;
            for (int i = 0; i < 3; ++i) {
                g.vel[i] = (g.vel[i] - 2.f * vn * r.normal[i]) * (flat ? kFloorKeep : kWallKeep);
            }
        }
        for (int i = 0; i < 3; ++i) {
            g.pos[i] += r.normal[i] * 0.05f;
        }
        if (r.normal[2] > 0.7f) {
            g.floorT = 3;
        }
    } else if (g.floorT > 0) {
        --g.floorT;
    }
    if (g.floorT > 0 && dot3(g.vel, g.vel) < kRestSpeed * kRestSpeed) {
        g.vel[0] = g.vel[1] = g.vel[2] = 0.f;
        g.rest = true;
    }
}

void World::throwNade(const PmWorld &w,
                      const float eye[3],
                      const float forward[3],
                      float speed,
                      double born,
                      int owner,
                      cs::Id id,
                      unsigned uid,
                      bool mirror,
                      float catchUpMs) {
    Grenade g;
    g.owner = owner;
    g.id = id;
    g.born = born;
    g.uid = uid;
    g.mirror = mirror;
    const float z[3] = {0, 0, 0};
    const float ahead[3] = {
        eye[0] + forward[0] * 12.f, eye[1] + forward[1] * 12.f, eye[2] + forward[2] * 12.f};
    const SweepResult r = sweepWorld(w, eye, ahead, z, z);
    for (int i = 0; i < 3; ++i) {
        g.pos[i] = (r.startsolid || r.hit) ? eye[i] : ahead[i];
    }
    for (int i = 0; i < 3; ++i) {
        g.vel[i] = forward[i] * speed;
    }
    if (speed > 0.f) {
        for (int i = 0; i < 10; ++i) {
            step(w, g, 10.f);
        }
    }
    for (float t = kStepMs; t <= std::min(catchUpMs, 1000.f); t += kStepMs) {
        step(w, g, kStepMs);
    }
    if (int(nades.size()) >= kMaxNades) {
        nades.erase(nades.begin());
    }
    nades.push_back(g);
}

void World::update(const PmWorld &w, double now, std::vector<Blast> &out) {
    if (last < 0) {
        last = now;
    }
    accum = std::min(accum + float(std::max(now - last, 0.0) * 1000.0), 250.f);
    last = now;
    while (accum >= kStepMs) {
        accum -= kStepMs;
        for (Grenade &g : nades) {
            step(w, g, kStepMs);
        }
    }
    for (size_t i = 0; i < nades.size();) {
        if (now - nades[i].born >=
            cs::nadeFuse(nades[i].id) + (nades[i].mirror ? kMirrorGrace : 0.0)) {
            Blast b;
            for (int k = 0; k < 3; ++k) {
                b.pos[k] = nades[i].pos[k];
            }
            b.owner = nades[i].owner;
            b.id = nades[i].id;
            b.uid = nades[i].uid;
            b.mirror = nades[i].mirror;
            out.push_back(b);
            nades.erase(nades.begin() + long(i));
        } else {
            ++i;
        }
    }
}

bool World::take(unsigned uid, Grenade &out) {
    if (!uid) {
        return false;
    }
    for (size_t i = 0; i < nades.size(); ++i) {
        if (nades[i].uid == uid) {
            out = nades[i];
            nades.erase(nades.begin() + long(i));
            return true;
        }
    }
    return false;
}

void blastImpulse(const BlastHit &h, float out[3]) {
    out[0] = out[1] = out[2] = 0.f;
    if (!h.hit) {
        return;
    }
    const float force = std::min(h.damage * 5.f * kKnockScale, kKnockMax);
    for (int i = 0; i < 3; ++i) {
        out[i] = h.dir[i] * force;
    }
}

BlastHit blastOnBody(const float blast[3], const float body[3]) {
    BlastHit h;
    const float d[3] = {body[0] - blast[0], body[1] - blast[1], body[2] - blast[2]};
    h.dist = std::sqrt(dot3(d, d));
    if (h.dist > 1e-6f) {
        for (int i = 0; i < 3; ++i) {
            h.dir[i] = d[i] / h.dist;
        }
    }
    if (h.dist < kBlastRadius) {
        h.hit = true;
        h.damage = kBlastDamage * (1.f - h.dist / kBlastRadius);
    }
    return h;
}

FlashResult
flashExposure(const float flash[3], const float eye[3], float yaw, float pitch, bool seen) {
    FlashResult r;
    if (!seen) {
        return r;
    }
    const float d[3] = {flash[0] - eye[0], flash[1] - eye[1], flash[2] - eye[2]};
    const float dist = std::sqrt(dot3(d, d));
    if (dist > kFlashRange) {
        return r;
    }
    const float D = 0.017453292f, y = yaw * D, p = pitch * D;
    const float fwd[3] = {std::cos(y) * std::cos(p), std::sin(y) * std::cos(p), -std::sin(p)};
    const float dotv = dist > 1e-4f ? dot3(fwd, d) / dist : 1.f;
    const float facing = std::clamp(0.6f + 0.4f * dotv / 0.5f, 0.2f, 1.f);
    const float distK =
        dist <= kFlashClose ? 1.f : 1.f - 0.7f * (dist - kFlashClose) / (kFlashRange - kFlashClose);
    const float k = facing * distK;
    r.hold = 4.5f * k;
    r.total = 7.5f * k;
    return r;
}

void Smoke::add(const float pos[3], double born, int owner) {
    clouds.push_back({{pos[0], pos[1], pos[2]}, born, owner, born});
}

void Smoke::update(double nowS) {
    now = nowS;
    clouds.erase(std::remove_if(clouds.begin(),
                                clouds.end(),
                                [&](const SmokeCloud &c) { return now - c.born >= kSmokeLife; }),
                 clouds.end());
}

float Smoke::radiusAt(double age) {
    if (age < 0) {
        return 0.f;
    }
    const float t = float(std::min(1.0, age / kSmokeGrow));
    return kSmokeRadius * (1.f - (1.f - t) * (1.f - t));
}

float Smoke::density(double age) {
    if (age < 0 || age >= kSmokeLife) {
        return 0.f;
    }
    const double left = kSmokeLife - age;
    return left >= kSmokeFade ? 1.f : float(left / kSmokeFade);
}

bool Smoke::blocks(const float a[3], const float b[3]) const {
    for (const SmokeCloud &c : clouds) {
        const double age = now - c.born;
        if (density(age) < 0.4f) {
            continue;
        }
        const float r = radiusAt(age) * 0.85f;
        if (r < 8.f) {
            continue;
        }
        const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        const float len2 = dot3(ab, ab);
        float t = 0.f;
        if (len2 > 1e-8f) {
            const float ca[3] = {c.pos[0] - a[0], c.pos[1] - a[1], c.pos[2] - a[2]};
            t = std::clamp(dot3(ca, ab) / len2, 0.f, 1.f);
        }
        const float p[3] = {
            a[0] + ab[0] * t - c.pos[0], a[1] + ab[1] * t - c.pos[1], a[2] + ab[2] * t - c.pos[2]};
        if (dot3(p, p) < r * r) {
            return true;
        }
    }
    return false;
}

float Smoke::thicknessAt(const float p[3]) const {
    float best = 0.f;
    for (const SmokeCloud &c : clouds) {
        const double age = now - c.born;
        const float r = radiusAt(age);
        if (r < 8.f) {
            continue;
        }
        const float d[3] = {p[0] - c.pos[0], p[1] - c.pos[1], p[2] - c.pos[2]};
        const float dist = std::sqrt(dot3(d, d));
        if (dist >= r) {
            continue;
        }
        best = std::max(best, density(age) * (1.f - dist / r * 0.5f));
    }
    return best;
}

} // namespace nade
