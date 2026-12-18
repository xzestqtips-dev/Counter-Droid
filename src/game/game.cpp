#include "game/game.h"
#include "platform/gamefs.h"
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <array>
#include <sstream>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_filesystem.h>
#include "render/mdl.h"

static constexpr float kHeadBoxPad = 1.0f;
static constexpr float kBodyBoxPad = 0.5f;
// Broad phase margin around the 32x32x72 hull: running / reload / aim poses put limbs outside it,
// and a bullet that misses the hull used to skip the hitbox test entirely.
static constexpr float kBroadPadXY = 14.f;
static constexpr float kBroadPadZ = 6.f;

void Game::init(const std::string& assets, const std::string& mapName, bool debugLoadout) {
    std::string err;
    hasMap_ =
        !mapName.empty() && map_.load(assets + "maps/", mapName, &err, mdl::defaultFileReader());
    loadHitboxes(assets);
    {
        size_t n = 0;
        void* d = gfs::load((assets + "botm.cfg").c_str(), &n);
        if (d) {
            const int k = bots_.loadNames(std::string(static_cast<const char*>(d), n));
            SDL_free(d);
            SDL_Log("botm.cfg: %d bot names", k);
        } else {
            SDL_Log("botm.cfg not found, using built-in bot names");
        }
    }
    world_.boxes.clear();
    world_.mesh.clear();
    if (hasMap_) {
        for (const map::Tri& t : map_.tris()) {
            if (t.solid) {
                world_.mesh.add(t.p[0], t.p[1], t.p[2], map_.surfaceOf(t.tex));
            }
        }
        world_.mesh.build();
        world_.waterVols.clear();
        world_.ladderVols.clear();
        for (const map::Map::Volume& v : map_.waterVolumes()) {
            world_.waterVols.push_back(
                Box{{v.mn[0], v.mn[1], v.mn[2]}, {v.mx[0], v.mx[1], v.mx[2]}});
        }
        for (const map::Map::Volume& v : map_.ladderVolumes()) {
            world_.ladderVols.push_back(
                Box{{v.mn[0], v.mn[1], v.mn[2]}, {v.mx[0], v.mx[1], v.mx[2]}});
        }
        SDL_Log("map %s: %zu triangles, %zu spawns", mapName.c_str(), map_.tris().size(),
                map_.spawns().size());
    } else {
        if (!mapName.empty()) {
            SDL_Log("map %s not loaded (%s), using the box test level", mapName.c_str(),
                    err.c_str());
        }
        world_.buildTestLevel();
    }
    startNavPrebuild();
    const float spawn[3] = {0, 0, 40};
    pm_.init(&world_, spawn);
    pm_.setActorId(kActorPlayer);
    bots_.kickAll();
    respawn(false);
    arsenal_.reset();
    arsenal_.setSeed(0xC516u);
    brass_.setSeed(0xB1A55u);
    eco_.reset();
    buyTimeLeft_ = eco::kBuyTime;
    arsenal_.give(cs::Id::Knife);
    if (debugLoadout) {
        arsenal_.give(cs::Id::USP);
        arsenal_.give(cs::Id::AK47);
    } else {
        giveDefaultPistol();
    }
    tick(UserCmd{}, 0.01f);
}

bool Game::traceRay(const cs::Vec3& a, const cs::Vec3& b, cs::TraceHit& out) const {
    const float s[3] = {a.x, a.y, a.z}, e[3] = {b.x, b.y, b.z}, z[3] = {0, 0, 0};
    SweepResult r = sweepWorld(world_, s, e, z, z);
    const bool worldHit = r.hit || r.startsolid;
    float worldT = !worldHit ? 2.f : (r.startsolid ? 0.f : r.fraction);

    const float d[3] = {e[0] - s[0], e[1] - s[1], e[2] - s[2]};
    float bestT = worldT;
    int bestId = -1;
    float bestZ = 0;
    float bestLo = 0, bestHi = 1;
    int bestGroup = -1;
    auto slab = [&](const float* mn, const float* mx, float& tin) {
        tin = 0.f;
        float tout = 1.f;
        for (int i = 0; i < 3; ++i) {
            if (std::fabs(d[i]) < 1e-9f) {
                if (s[i] < mn[i] || s[i] > mx[i]) {
                    return false;
                }
                continue;
            }
            float t1 = (mn[i] - s[i]) / d[i], t2 = (mx[i] - s[i]) / d[i];
            if (t1 > t2) {
                std::swap(t1, t2);
            }
            tin = std::max(tin, t1);
            tout = std::min(tout, t2);
            if (tin > tout) {
                return false;
            }
        }
        return true;
    };
    for (const ActorBox& ab : world_.actors) {
        if (ab.id == shooter_ || ab.box.mn[2] < -1e5f) {
            continue;
        }
        float tin;
        float bmn[3] = {ab.box.mn[0], ab.box.mn[1], ab.box.mn[2]},
              bmx[3] = {ab.box.mx[0], ab.box.mx[1], ab.box.mx[2]};
        if (const auto xf = actorXf_.find(ab.id); xf != actorXf_.end()) {
            for (int i = 0; i < 3; ++i) {
                const float dd = std::fabs(xf->second.pos[i] - (ab.box.mn[i] + ab.box.mx[i]) * .5f);
                bmn[i] -= dd;
                bmx[i] += dd;
            }
        }
        float pmn[3] = {bmn[0] - kBroadPadXY, bmn[1] - kBroadPadXY, bmn[2] - kBroadPadZ},
              pmx[3] = {bmx[0] + kBroadPadXY, bmx[1] + kBroadPadXY, bmx[2] + kBroadPadZ};
        if (!slab(pmn, pmx, tin) || tin >= bestT) {
            continue;
        }
        int grp = -1;
        float ht = tin;
        const int hb = actorHitboxes(ab, s, e, ht, grp);
        if (hb == 0) {
            continue;
        }
        if (hb > 0) {
            if (ht >= bestT) {
                continue;
            }
            tin = ht;
        } else if (!slab(bmn, bmx, tin) || tin >= bestT) {
            continue; // no hitboxes: plain hull test
        }
        bestT = tin;
        bestId = ab.id;
        bestLo = ab.box.mn[2];
        bestHi = ab.box.mx[2];
        bestGroup = hb > 0 ? grp : -1;
    }
    for (int i = 0; i < int(targets_.size()); ++i) {
        const Target& t = targets_[i];
        if (t.health <= 0) {
            continue;
        }
        const float mn[3] = {t.pos[0] - 16, t.pos[1] - 16, t.pos[2] - 36},
                    mx[3] = {t.pos[0] + 16, t.pos[1] + 16, t.pos[2] + 36};
        float tin;
        if (!slab(mn, mx, tin) || tin >= bestT) {
            continue;
        }
        bestT = tin;
        bestId = kTargetBase + i;
        bestLo = mn[2];
        bestHi = mx[2];
        bestGroup = -1;
    }
    if (bestId >= 0) {
        bestZ = s[2] + d[2] * bestT;
        out = cs::TraceHit{};
        out.fraction = bestT;
        out.endPos = {s[0] + d[0] * bestT, s[1] + d[1] * bestT, bestZ};
        out.normal = {0, 0, 1};
        out.entity = bestId;
        out.texture = 'F';
        out.hitgroup = bestGroup > 0
                           ? bestGroup
                           : hitgroupAt((bestZ - bestLo) / std::max(1.f, bestHi - bestLo));
        out.solidBsp = false;
        return true;
    }
    if (!worldHit) {
        return false;
    }
    out = cs::TraceHit{};
    out.fraction = r.startsolid ? 0.f : r.fraction;
    out.endPos = {r.endpos[0], r.endpos[1], r.endpos[2]};
    out.normal = {r.normal[0], r.normal[1], r.normal[2]};
    out.entity = -1;
    out.solidBsp = true;
    out.texture = r.surf ? r.surf : 'C';
    return true;
}

void Game::loadHitboxes(const std::string& assets) {
    hbReady_ = false;
    hbStand_.clear();
    hbDuck_.clear();
    std::string err;
    if (!hbModel_.load(assets + "models/player/leet/leet.mdl", &err, mdl::defaultFileReader())) {
        SDL_Log("hitboxes: leet.mdl not loaded (%s), using hull height groups", err.c_str());
        return;
    }
    if (hbModel_.hitboxes().empty()) {
        SDL_Log("hitboxes: leet.mdl has none, using hull height groups");
        return;
    }
    const int idle = hbModel_.findSequence("idle1"), duck = hbModel_.findSequence("crouch_idle");
    const int fallback = hbModel_.sequences().empty() ? -1 : 0;
    hbModel_.pose(idle >= 0 ? idle : fallback, 0.f, hbStand_);
    hbModel_.pose(duck >= 0 ? duck : (idle >= 0 ? idle : fallback), 0.f, hbDuck_);
    hbReady_ = true;
    SDL_Log("hitboxes: %zu boxes from leet.mdl", hbModel_.hitboxes().size());
}

int Game::actorHitboxes(const ActorBox& ab, const float s[3], const float e[3], float& t,
                        int& group) const {
    if (!hbReady_) {
        return -1;
    }
    float yaw;
    if (ab.id == kActorPlayer) {
        yaw = player_.yaw;
    } else if (const bot::Bot* b = bots_.byId(ab.id)) {
        yaw = b->yaw;
    } else {
        return -1;
    }
    const bool duck = ab.box.mx[2] - ab.box.mn[2] < 54.f;
    float ox = (ab.box.mn[0] + ab.box.mx[0]) * .5f, oy = (ab.box.mn[1] + ab.box.mx[1]) * .5f,
          oz = (ab.box.mn[2] + ab.box.mx[2]) * .5f;
    if (const auto xf = actorXf_.find(ab.id); xf != actorXf_.end()) {
        ox = xf->second.pos[0];
        oy = xf->second.pos[1];
        oz = xf->second.pos[2];
        yaw = xf->second.yaw;
    }
    const float k = 0.0174532925f, c = std::cos(yaw * k), sn = std::sin(yaw * k);
    auto toModel = [&](const float* p, float* o) {
        const float dx = p[0] - ox, dy = p[1] - oy;
        o[0] = dx * c + dy * sn;
        o[1] = -dx * sn + dy * c;
        o[2] = p[2] - oz;
    };
    float ms[3], me[3];
    toModel(s, ms);
    toModel(e, me);
    float tt = 0.f;
    int g = 0;
    const auto ap = actorPose_.find(ab.id);
    const std::vector<mdl::Mat34>& pose =
        (ap != actorPose_.end() && !ap->second.empty()) ? ap->second : (duck ? hbDuck_ : hbStand_);
    if (!hbModel_.traceHitboxes(pose, ms, me, tt, &g, nullptr, kHeadBoxPad, kBodyBoxPad, true)) {
        return 0;
    }
    t = tt;
    group = g;
    return 1;
}

int Game::hitgroupAt(float f) {
    return f > 0.82f ? 1 : f > 0.60f ? 2 : f > 0.42f ? 3 : 6;
}

void Game::addImpactDecal(const cs::Vec3& a, const cs::Vec3& b, const cs::TraceHit& h) {
    if (h.entity >= 0 || h.fraction <= 0.f || h.fraction >= 1.f) {
        return;
    }
    const float nl =
        std::sqrt(h.normal.x * h.normal.x + h.normal.y * h.normal.y + h.normal.z * h.normal.z);
    if (nl < 0.5f) {
        return;
    }
    float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const float dl = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dl < 1e-4f) {
        return;
    }
    const float nx = h.normal.x / nl, ny = h.normal.y / nl, nz = h.normal.z / nl;
    if ((nx * dx + ny * dy + nz * dz) / dl > -0.02f) {
        return;
    }
    const float pos[3] = {h.endPos.x, h.endPos.y, h.endPos.z}, n[3] = {nx, ny, nz};
    pushDecal(pos, n, true);
    {
        const char surf = hasMap_ ? world_.mesh.surfaceNear(pos, 4.f) : 0;
        if (surf == 'M' || surf == 'G') {
            impactSparks(pos, n, false);
        } else if (surf == 'V') {
            impactSparks(pos, n, true);
        }
    }
    if (sndNext() % 5u < 2u) {
        const char surf = hasMap_ ? world_.mesh.surfaceNear(pos, 4.f) : 0;
        const bool metal = surf == 'M' || surf == 'V' || surf == 'G';
        queueWorldSound(std::string(metal ? "weapons/ric_metal-" : "weapons/ric_conc-") +
                            (sndNext() & 1u ? "1" : "2") + ".wav",
                        pos, 0.9f, 1.f, 0.96f + float(sndNext() % 16u) / 100.f, false);
    }
}

void Game::muzzleSmoke(int shooter, cs::Id id, bool silenced, const float origin[3],
                       const float fwd[3]) {
    if (silenced || id == cs::Id::Knife || id == cs::Id::HEGrenade || id == cs::Id::Flashbang ||
        id == cs::Id::Smoke || puffs_.size() + 40 >= size_t(puff::kMaxInstances)) {
        return;
    }
    const float fl = std::sqrt(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    if (fl < 1e-3f) {
        return;
    }
    const float f[3] = {fwd[0] / fl, fwd[1] / fl, fwd[2] / fl};
    // right = f x z, up = right x f (muzzle sits slightly right of and below the eye)
    float rx = f[1], ry = -f[0];
    const float rl = std::sqrt(rx * rx + ry * ry);
    rx = rl > 1e-4f ? rx / rl : 1.f;
    ry = rl > 1e-4f ? ry / rl : 0.f;
    const float r[3] = {rx, ry, 0.f};
    const float u[3] = {0.f, 0.f, 1.f};
    const bool pistol = id == cs::Id::P228 || id == cs::Id::Glock18 || id == cs::Id::Elite ||
                        id == cs::Id::FiveSeven || id == cs::Id::USP || id == cs::Id::Deagle;
    nadeRng_ ^= nadeRng_ << 13;
    nadeRng_ ^= nadeRng_ >> 17;
    nadeRng_ ^= nadeRng_ << 5;
    const float jit = float(nadeRng_ & 0xFFFF) / 65535.f;
    float pos[3], vel[3];
    for (int i = 0; i < 3; ++i) {
        pos[i] = origin[i] + f[i] * 26.f + r[i] * 3.5f + u[i] * -3.5f;
        vel[i] = f[i] * 18.f + u[i] * (8.f + jit * 6.f);
    }
    const int variant = pistol ? puff::kPistolSmoke + int((nadeRng_ >> 8) % 2u)
                               : puff::kRifleSmoke + int((nadeRng_ >> 8) % 3u);
    const bool big = id == cs::Id::M249 || id == cs::Id::AWP || id == cs::Id::Deagle ||
                     id == cs::Id::XM1014 || id == cs::Id::M3;
    nadePuff(pos, vel, (pistol ? 0.22f : 0.3f) * (big ? 1.4f : 1.f) * (0.85f + jit * 0.3f),
             0.55f + jit * 0.25f, false, 0, 0.f, variant);
    // Third-person muzzle flash for everyone but the local player (who has the viewmodel flash).
    if (shooter != kActorPlayer) {
        const bool smg = id == cs::Id::MAC10 || id == cs::Id::TMP || id == cs::Id::UMP45 ||
                         id == cs::Id::MP5N || id == cs::Id::P90;
        const bool heavy = id == cs::Id::AWP || id == cs::Id::Scout || id == cs::Id::G3SG1 ||
                           id == cs::Id::SG550 || id == cs::Id::M249 || id == cs::Id::XM1014 ||
                           id == cs::Id::M3 || id == cs::Id::Deagle;
        const int fv = (pistol || smg) ? puff::kMuzzle1 : heavy ? puff::kMuzzle3 : puff::kMuzzle2;
        const float fs = fv == puff::kMuzzle1 ? 0.55f : fv == puff::kMuzzle3 ? 0.6f : 0.5f;
        float fp[3];
        for (int i = 0; i < 3; ++i) {
            fp[i] = origin[i] + f[i] * 24.f + r[i] * 6.f + u[i] * -7.f;
        }
        const float z[3] = {0, 0, 0};
        nadePuff(fp, z, fs * (0.85f + jit * 0.3f), 0.05f, false, 3, 0.f, fv);
    }
}

void Game::impactSparks(const float pos[3], const float n[3], bool steam) {
    if (puffs_.size() + 30 >= size_t(puff::kMaxInstances)) {
        return;
    }
    auto unit = [this]() {
        nadeRng_ ^= nadeRng_ << 13;
        nadeRng_ ^= nadeRng_ >> 17;
        nadeRng_ ^= nadeRng_ << 5;
        return float(nadeRng_ & 0xFFFF) / 65535.f;
    };
    float p[3];
    for (int i = 0; i < 3; ++i) {
        p[i] = pos[i] + n[i] * 2.f;
    }
    const float z[3] = {0, 0, 0};
    if (steam) {
        float v[3] = {n[0] * 14.f, n[1] * 14.f, n[2] * 14.f + 12.f};
        nadePuff(p, v, 0.45f, 0.9f, true, 0, 0.f, puff::kSteam);
        return;
    }
    // Ricochet flash at the hit point, then a few sparks thrown off along the surface normal.
    nadePuff(p, z, 0.3f, 0.25f, false, 3, 0.f, puff::kRicho2);
    for (int i = 0; i < 4; ++i) {
        const float v[3] = {n[0] * 60.f + (unit() - .5f) * 90.f, n[1] * 60.f + (unit() - .5f) * 90.f,
                            n[2] * 60.f + (unit() - .5f) * 90.f + 20.f};
        nadePuff(p, v, 0.14f + unit() * 0.1f, 0.2f + unit() * 0.15f, false, 3, 0.f, puff::kSpark);
    }
}

void Game::pushDecal(const float pos[3], const float n[3], bool withPuff) {
    auto rnd = [this]() {
        decalRng_ ^= decalRng_ << 13;
        decalRng_ ^= decalRng_ >> 17;
        decalRng_ ^= decalRng_ << 5;
        return decalRng_;
    };
    decal::Instance d;
    for (int i = 0; i < 3; ++i) {
        d.pos[i] = pos[i];
        d.n[i] = n[i];
    }
    d.variant = int(rnd() % decal::kGunshotVariants);
    d.roll = float(rnd() & 0xFFFF) * (6.2831853f / 65536.f);
    if (decals_.size() >= size_t(decal::kMaxInstances)) {
        decals_.erase(decals_.begin());
    }
    decals_.push_back(d);
    if (!withPuff) {
        return;
    }
    puff::Instance p;
    for (int i = 0; i < 3; ++i) {
        p.pos[i] = d.pos[i] + d.n[i] * puff::kPushOut;
        p.vel[i] = d.n[i] * puff::kDrift;
    }
    p.vel[2] += puff::kRise;
    p.age = 0;
    p.variant = puff::kWall + int(rnd() % puff::kWallVariants);
    if (puffs_.size() >= size_t(puff::kMaxInstances)) {
        puffs_.erase(puffs_.begin());
    }
    puffs_.push_back(p);
}

void Game::pushBloodDecal(const float pos[3], const float n[3]) {
    decalRng_ ^= decalRng_ << 13;
    decalRng_ ^= decalRng_ >> 17;
    decalRng_ ^= decalRng_ << 5;
    const uint32_t r1 = decalRng_;
    decalRng_ ^= decalRng_ << 13;
    decalRng_ ^= decalRng_ >> 17;
    decalRng_ ^= decalRng_ << 5;
    const uint32_t r2 = decalRng_;
    decal::Instance d;
    for (int i = 0; i < 3; ++i) {
        d.pos[i] = pos[i];
        d.n[i] = n[i];
    }
    d.variant = decal::kGunshotVariants + int(r1 % decal::kBloodVariants);
    d.roll = float(r2 & 0xFFFF) * (6.2831853f / 65536.f);
    if (decals_.size() >= size_t(decal::kMaxInstances)) {
        decals_.erase(decals_.begin());
    }
    decals_.push_back(d);
}

void Game::bloodBurst(const cs::Vec3& at, const cs::Vec3& dir, float dmg) {
    const float dl = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (dl < 1e-4f || puffs_.size() + 24 >= size_t(puff::kMaxInstances)) {
        return;
    }
    const float d[3] = {dir.x / dl, dir.y / dl, dir.z / dl};
    const float p[3] = {at.x, at.y, at.z};
    auto unit = [this]() {
        nadeRng_ ^= nadeRng_ << 13;
        nadeRng_ ^= nadeRng_ >> 17;
        nadeRng_ ^= nadeRng_ << 5;
        return float(nadeRng_ & 0xFFFF) / 65535.f;
    };
    auto blood = [&](const float pos[3], const float vel[3], float scale, float life, float grav,
                     int variant) {
        nadePuff(pos, vel, scale, life, true, puff::kBloodFire, 0.f, variant);
        puffs_.back().grav = grav;
    };
    // One spray puff pushed along the bullet, then droplets that fall (more of them for bigger hits).
    const float sv[3] = {d[0] * 45.f, d[1] * 45.f, d[2] * 45.f};
    blood(p, sv, 0.55f + std::min(dmg, 60.f) * 0.006f, 0.35f, 0.f, puff::kBloodSpray);
    const int drops = dmg < 10.f ? 2 : dmg < 25.f ? 4 : 7;
    for (int i = 0; i < drops; ++i) {
        const float v[3] = {d[0] * 70.f + (unit() - .5f) * 90.f, d[1] * 70.f + (unit() - .5f) * 90.f,
                            d[2] * 70.f + (unit() - .5f) * 90.f + 40.f};
        blood(p, v, 0.7f + unit() * 0.5f, 0.45f + unit() * 0.25f, 520.f, puff::kBloodDrop);
    }
}

void Game::bleedOntoWorld(const cs::Vec3& at, const cs::Vec3& dir, float dmg) {
    if (dmg <= 0.f) {
        return;
    }
    bloodBurst(at, dir, dmg);
    const float dl = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (dl < 1e-4f) {
        return;
    }
    const float ux = dir.x / dl, uy = dir.y / dl, uz = dir.z / dl;
    const float noise = dmg < 10.f ? 0.1f : dmg < 25.f ? 0.2f : 0.3f;
    const int count = dmg < 10.f ? 1 : dmg < 25.f ? 2 : 4;
    auto jitter = [this, noise]() {
        decalRng_ ^= decalRng_ << 13;
        decalRng_ ^= decalRng_ >> 17;
        decalRng_ ^= decalRng_ << 5;
        return (float(decalRng_ & 0xFFFF) / 65535.f * 2.f - 1.f) * noise;
    };
    for (int i = 0; i < count; ++i) {
        const float v[3] = {ux + jitter(), uy + jitter(), uz + jitter()};
        const float s[3] = {at.x, at.y, at.z},
                    e[3] = {at.x + v[0] * 172.f, at.y + v[1] * 172.f, at.z + v[2] * 172.f},
                    z[3] = {0, 0, 0};
        const SweepResult r = sweepWorld(world_, s, e, z, z);
        if (!r.hit || r.startsolid || r.fraction <= 0.f || r.fraction >= 1.f) {
            continue;
        }
        const float nl = std::sqrt(r.normal[0] * r.normal[0] + r.normal[1] * r.normal[1] +
                                   r.normal[2] * r.normal[2]);
        if (nl < 0.5f) {
            continue;
        }
        const float n[3] = {r.normal[0] / nl, r.normal[1] / nl, r.normal[2] / nl};
        if (n[0] * v[0] + n[1] * v[1] + n[2] * v[2] >= -0.02f) {
            continue;
        }
        pushBloodDecal(r.endpos, n);
    }
}

bool Game::addExitDecal(const cs::Vec3& a, const cs::Vec3& b, const cs::TraceHit& h) {
    if (h.entity >= 0 || h.fraction <= 0.f || h.fraction >= 1.f) {
        return false;
    }
    const float nl =
        std::sqrt(h.normal.x * h.normal.x + h.normal.y * h.normal.y + h.normal.z * h.normal.z);
    float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const float dl = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (nl < 0.5f || dl < 1e-4f) {
        return false;
    }
    const float n[3] = {h.normal.x / nl, h.normal.y / nl, h.normal.z / nl};
    if ((n[0] * dx + n[1] * dy + n[2] * dz) / dl < 0.02f) {
        return false;
    }
    const float pos[3] = {h.endPos.x, h.endPos.y, h.endPos.z};
    pushDecal(pos, n, false);
    return true;
}

void Game::addPenetrationExit(const cs::Vec3& entry, const cs::Vec3& entryNormal,
                              const cs::Vec3& resume) {
    float dx = resume.x - entry.x, dy = resume.y - entry.y, dz = resume.z - entry.z;
    const float dl = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dl < 1e-3f) {
        return;
    }
    dx /= dl;
    dy /= dl;
    dz /= dl;
    cs::TraceHit bh;
    if (traceRay(resume, entry, bh) && bh.entity < 0 && bh.fraction > 0.f && bh.fraction < 1.f &&
        (1.f - bh.fraction) * dl > 1.5f) {
        float nl = std::sqrt(bh.normal.x * bh.normal.x + bh.normal.y * bh.normal.y +
                             bh.normal.z * bh.normal.z);
        if (nl >= 0.5f) {
            float n[3] = {bh.normal.x / nl, bh.normal.y / nl, bh.normal.z / nl};
            if (n[0] * dx + n[1] * dy + n[2] * dz < 0.f) {
                n[0] = -n[0];
                n[1] = -n[1];
                n[2] = -n[2];
            }
            const float pos[3] = {bh.endPos.x, bh.endPos.y, bh.endPos.z};
            pushDecal(pos, n, false);
            return;
        }
    }
    cs::TraceHit probe;
    if (traceRay(resume, {resume.x + dx * 0.5f, resume.y + dy * 0.5f, resume.z + dz * 0.5f},
                 probe) &&
        probe.fraction <= 0.f) {
        return;
    }
    const float n[3] = {-entryNormal.x, -entryNormal.y, -entryNormal.z},
                pos[3] = {entry.x, entry.y, entry.z};
    pushDecal(pos, n, false);
}

namespace {

float armorRatio(cs::Id id) {
    switch (id) {
    case cs::Id::AK47:
    case cs::Id::Galil: return 1.55f;
    case cs::Id::M4A1:
    case cs::Id::AUG:
    case cs::Id::SG552:
    case cs::Id::Famas: return 1.4f;
    case cs::Id::AWP: return 1.95f;
    case cs::Id::Scout: return 1.7f;
    case cs::Id::G3SG1: return 1.65f;
    case cs::Id::SG550: return 1.45f;
    case cs::Id::Deagle: return 1.4f;
    case cs::Id::FiveSeven:
    case cs::Id::P90: return 1.5f;
    case cs::Id::M249: return 1.5f;
    case cs::Id::Glock18:
    case cs::Id::P228:
    case cs::Id::Elite: return 1.05f;
    default: return 1.0f;
    }
}
} // namespace

void Game::applyHitReaction(int attacker, int victim, int hitgroup, cs::Id weapon) {
    bot::Bot* vb = victim == kActorPlayer ? nullptr : bots_.byId(victim);
    bot::Bot* ab = attacker == kActorPlayer ? nullptr : bots_.byId(attacker);
    if (victim != kActorPlayer && !vb) {
        return;
    }
    const bool ducking = victim == kActorPlayer ? player_.ducking : vb->ducking;
    cs::HitSlow& hs = victim == kActorPlayer ? playerHitSlow_ : vb->hitSlow;
    if (!cs::largeFlinch(ducking, hitgroup, weapon)) {
        hs.hit(cs::kHitSlowSmall);
        return;
    }
    const float* vv = victim == kActorPlayer ? player_.velocity : vb->velocity;
    if (std::sqrt(vv[0] * vv[0] + vv[1] * vv[1] + vv[2] * vv[2]) >= cs::kHitKnockbackMaxSpeed) {
        return;
    }
    const float* ap = attacker == kActorPlayer ? player_.origin : (ab ? ab->origin : nullptr);
    const float* vp = victim == kActorPlayer ? player_.origin : vb->origin;
    if (ap) {
        const float dx = vp[0] - ap[0], dy = vp[1] - ap[1], l = std::hypot(dx, dy);
        if (l > 1.f) {
            const float dv[3] = {dx / l * cs::kHitKnockback, dy / l * cs::kHitKnockback, 0.f};
            if (victim == kActorPlayer) {
                pm_.addVelocity(dv);
            } else {
                vb->knock(dv);
            }
        }
    }
    hs.hit(cs::kHitSlowLarge);
}

bool Game::damage(int attacker, int victim, float dmg, int hitgroup, cs::Id weapon) {
    bot::Bot* vb = victim == kActorPlayer ? nullptr : bots_.byId(victim);
    bot::Bot* ab = attacker == kActorPlayer ? nullptr : bots_.byId(attacker);
    if (victim == kActorPlayer ? dead_ : (!vb || !vb->alive)) {
        return false;
    }
    const bool vct = victim == kActorPlayer ? ct_ : vb->ct;
    const bool act = attacker == kActorPlayer ? ct_ : (ab ? ab->ct : !vct);
    if (attacker != victim && vct == act && !freeForAll() && !(active_ && cfg_.friendlyFire)) {
        return false;
    }
    if (vb && vb->remote) {
        if (attacker == kActorPlayer && netOut_ && netHits_.size() < 64) {
            netHits_.push_back({victim, dmg, hitgroup, weapon});
        }
        if (attacker == kActorPlayer && dmg > 0.f) {
            dmgDealt_.push_back(
                {int(std::ceil(dmg * cs::hitgroupMultiplier(hitgroup))), hitgroup == 1});
        }
        return false;
    }
    dmg *= cs::hitgroupMultiplier(hitgroup);
    if (bleed_.valid) {
        bleedOntoWorld(bleed_.pos, bleed_.dir, dmg);
    }
    eco::Economy& ve = victim == kActorPlayer ? eco_ : vb->eco;
    const bool armored =
        ve.armor() > 0 && (hitgroup != 6 && hitgroup != 7) && (hitgroup != 1 || ve.helmet());
    {
        const unsigned r = sndNext() % 3u;
        const std::string n =
            hitgroup == 1 ? (armored ? std::string("player/bhit_helmet-1.wav")
                                     : "player/headshot" + std::to_string(r + 1) + ".wav")
                          : (armored ? std::string("player/bhit_kevlar-1.wav")
                                     : "player/bhit_flesh-" + std::to_string(r + 1) + ".wav");
        const float* vp = victim == kActorPlayer ? player_.origin : vb->origin;
        if (hitgroup != 1) {
            queueWorldSound(n, vp, 1.f, 0.8f, 1.f, victim == kActorPlayer);
        } else if (victim == kActorPlayer || attacker == kActorPlayer) {
            queueWorldSound(n, player_.origin, 1.f, 0.8f, 1.f, true);
        }
    }
    if (armored) {
        const float ratio = armorRatio(weapon) * 0.5f, toHealth = dmg * ratio;
        float soak = (dmg - toHealth) * 0.5f;
        if (soak > float(ve.armor())) {
            soak = float(ve.armor()) * 2.f;
            dmg = dmg - soak;
            ve.setArmor(0, false);
        } else {
            dmg = toHealth;
            ve.setArmor(ve.armor() - int(soak), ve.helmet());
        }
    }
    if (attacker == kActorPlayer && victim != kActorPlayer && dmg > 0.f) {
        dmgDealt_.push_back({int(std::ceil(dmg)), hitgroup == 1});
    }
    bool died;
    if (victim == kActorPlayer) {
        health_ -= int(std::ceil(dmg));
        died = health_ <= 0;
        ++painSerial_;
        painHitGroup_ = hitgroup;
        if (ab) {
            painFrom_[0] = ab->origin[0];
            painFrom_[1] = ab->origin[1];
        } else {
            painFrom_[0] = player_.origin[0];
            painFrom_[1] = player_.origin[1];
        }
        if (!died) {
            const float dx = painFrom_[0] - player_.origin[0],
                        dy = painFrom_[1] - player_.origin[1], l = std::hypot(dx, dy);
            const float yr = player_.yaw * 0.01745329252f;
            const float side = l > 1.f ? (dx * std::sin(yr) - dy * std::cos(yr)) / l : 0.f;
            shake_.hit(float(dmg), -side);
        }
        if (died) {
            killerId_ = attacker == kActorPlayer ? 0 : attacker;
            killedBy_ = KilledBy();
            if (ab && attacker != kActorPlayer) {
                killedBy_.valid = true;
                killedBy_.name = ab->name;
                killedBy_.weapon = weapon;
                killedBy_.headshot = hitgroup == 1;
                killedBy_.distance = int(std::hypot(ab->origin[0] - player_.origin[0],
                                                    ab->origin[1] - player_.origin[1]) /
                                             52.5f +
                                         0.5f);
            }
            killPlayer();
        }
    } else {
        if (attacker != victim && dmg > 0.f && !vb->remote) {
            const float* ap =
                attacker == kActorPlayer ? player_.origin : (ab ? ab->origin : nullptr);
            if (ap) {
                vb->hurtBy(ap, time_);
            }
        }
        died = vb->takeDamage(dmg, hitgroup, time_);
        vb->lastHitGroup = hitgroup;
    }
    if (!died && attacker != victim && dmg > 0.f && cs::causesFlinch(weapon)) {
        applyHitReaction(attacker, victim, hitgroup, weapon);
    }
    if (!died) {
        return false;
    }
    if (hitgroup == 1 && (victim == kActorPlayer || attacker == kActorPlayer)) {
        queueWorldSound("player/headshot.wav", player_.origin, 1.f, 0.4f, 1.f, true);
    }
    if (vb) {
        queueWorldSound(deathSound(), vb->origin, 1.f, 0.8f, 1.f, false);
    }
    if (vb && !vb->knivesOnly) {
        dropOnDeath(vb->arsenal, vb->origin, vb->yaw, vb->velocity, false, nullptr,
                    attacker == kActorPlayer);
    }

    const std::string vn = victim == kActorPlayer ? "You" : vb->name,
                      an = attacker == kActorPlayer ? "You" : (ab ? ab->name : "World");
    if (attacker == kActorPlayer) {
        ++kills_;
        eco_.onKill(weapon);
    } else if (ab) {
        ++ab->kills;
        ab->eco.onKill(weapon);
        ab->cheerKill(time_);
    }
    feed_.push_back(
        {an + " killed " + vn + " [" + cs::name(weapon) + (hitgroup == 1 ? ", headshot]" : "]"),
         0.f, attacker == kActorPlayer, victim == kActorPlayer});
    killEvents_.push_back(
        {attacker == kActorPlayer ? playerName_ : (ab ? ab->name : std::string("World")),
         victim == kActorPlayer ? playerName_ : vb->name, cs::name(weapon), hitgroup == 1,
         attacker == kActorPlayer ? ct_ : (ab ? ab->ct : false),
         victim == kActorPlayer ? ct_ : vb->ct, attacker == kActorPlayer, victim == kActorPlayer});
    if (killEvents_.size() > 32) {
        killEvents_.erase(killEvents_.begin());
    }
    if (feed_.size() > 5) {
        feed_.erase(feed_.begin());
    }
    SDL_Log("%s", feed_.back().text.c_str());
    return true;
}

void Game::resolveShot(int shooter, const cs::ShotEvent& s) {
    shooter_ = shooter;
    {
        const float o[3] = {s.origin.x, s.origin.y, s.origin.z},
                    f[3] = {s.forward.x, s.forward.y, s.forward.z};
        muzzleSmoke(shooter, s.id, s.silenced, o, f);
    }

    auto hit = [this, shooter, &s](int ent, float d, int hg) {
        if (ent >= kTargetBase) {
            if (bleed_.valid) {
                bleedOntoWorld(bleed_.pos, bleed_.dir, d * cs::hitgroupMultiplier(hg));
            }
            damageTarget(ent - kTargetBase, int(d * cs::hitgroupMultiplier(hg)),
                         shooter == kActorPlayer);
        } else {
            damage(shooter, ent, d, hg, s.id);
        }
        bleed_.valid = false;
    };
    if (s.id == cs::Id::Knife) {
        const float fl = std::sqrt(s.forward.x * s.forward.x + s.forward.y * s.forward.y);
        const cs::Vec3 right{fl > 1e-4f ? s.forward.y / fl : 0.f,
                             fl > 1e-4f ? -s.forward.x / fl : 1.f, 0.f};
        const cs::Vec3 up{0.f, 0.f, 1.f};
        static const float off[5][2] = {{0, 0}, {-9, 0}, {9, 0}, {0, -9}, {0, 9}};
        cs::TraceHit k;
        bool got = false;
        float best = 2.f;
        for (const auto& o : off) {
            const cs::Vec3 to{s.origin.x + s.forward.x * s.distance + right.x * o[0] + up.x * o[1],
                              s.origin.y + s.forward.y * s.distance + right.y * o[0] + up.y * o[1],
                              s.origin.z + s.forward.z * s.distance + right.z * o[0] + up.z * o[1]};
            cs::TraceHit t;
            if (traceRay(s.origin, to, t) && t.entity >= 0 && t.fraction < best) {
                best = t.fraction;
                k = t;
                got = true;
            }
        }
        if (got) {
            float vy = 0.f;
            bool known = true;
            if (k.entity >= kTargetBase) {
                vy = targets_[k.entity - kTargetBase].yaw;
            } else if (k.entity == kActorPlayer) {
                vy = player_.yaw;
            } else if (const bot::Bot* vb = bots_.byId(k.entity)) {
                vy = vb->yaw;
            } else {
                known = false;
            }
            const float len =
                std::sqrt(s.forward.x * s.forward.x + s.forward.y * s.forward.y) + 1e-6f;
            const bool back = known && (s.forward.x * std::cos(vy * 0.0174533f) +
                                        s.forward.y * std::sin(vy * 0.0174533f)) /
                                               len >
                                           0.8f;
            bleed_ = Bleed{true, k.endPos, s.forward};
            hit(k.entity, s.damage * (back && s.distance < 40.f ? 3.f : 1.f), 0);
        }
        if (shooter == kActorPlayer) {
            SDL_Log("knife %s (%.0f)%s", s.distance < 40.f ? "stab" : "slash", s.damage,
                    got ? " hit" : " miss");
        }
        shooter_ = -1;
        return;
    }
    bool penPending = false;
    cs::Vec3 penEntry{}, penNormal{};
    auto trace = [&](const cs::Vec3& a, const cs::Vec3& b, cs::TraceHit& o) {
        const float ox = a.x - s.origin.x, oy = a.y - s.origin.y, oz = a.z - s.origin.z;
        const bool resumed = penPending && ox * ox + oy * oy + oz * oz > 0.25f;
        penPending = false;
        const bool any = traceRay(a, b, o);
        if (resumed) {
            const bool farFace = any && addExitDecal(a, b, o);
            if (!farFace) {
                addPenetrationExit(penEntry, penNormal, a);
            }
        }
        if (!any) {
            return false;
        }
        if (o.entity >= 0) {
            bleed_ = Bleed{true, o.endPos, cs::Vec3{b.x - a.x, b.y - a.y, b.z - a.z}};
        }
        addImpactDecal(a, b, o);
        if (o.entity < 0 && o.fraction > 0.f && o.fraction < 1.f) {
            const float nl = std::sqrt(o.normal.x * o.normal.x + o.normal.y * o.normal.y +
                                       o.normal.z * o.normal.z);
            const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z,
                        dl = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (nl >= 0.5f && dl > 1e-4f &&
                (o.normal.x * dx + o.normal.y * dy + o.normal.z * dz) / (nl * dl) < -0.02f) {
                penPending = true;
                penEntry = o.endPos;
                penNormal = {o.normal.x / nl, o.normal.y / nl, o.normal.z / nl};
            }
        }
        return true;
    };
    auto dmg = [&](int ent, float d, int hg, bool) { hit(ent, d, hg); };
    cs::resolve(s, trace, dmg);
    bleed_.valid = false;
    shooter_ = -1;
}

void Game::respawnPlayer(bool bonus) {
    dead_ = false;
    health_ = 100;
    playerHitSlow_.reset();
    if (bonus) {
        eco_.add(eco::kLossBase);
    }
    float o[3], yaw = 0;
    if (freeForAll() && pickDmSpawn(kActorPlayer, o, yaw)) {
        newRound();
        brass_.clear();
        puffs_.clear();
        clearNades();
        placePlayerAt(o, yaw);
    } else {
        respawn(ct_);
    }
    arsenal_.reset();
    arsenal_.give(cs::Id::Knife);
    giveDefaultPistol();
}

void Game::respawnBot(bot::Bot& b) {
    syncActors();
    float o[3], yaw = 0;
    if (freeForAll() ? !pickDmSpawn(b.id, o, yaw) : !findSpawn(b.ct, o, yaw, b.id)) {
        SDL_Log("respawn %s: no free spawn spot", b.name.c_str());
        return;
    }
    b.respawn(o, yaw);
    syncActors();
}

void Game::botGrenades(bot::Bot& b) {
    const cs::Id id = b.wantNade;
    b.wantNade = cs::Id::None;
    if (id == cs::Id::None) {
        return;
    }
    const float eye[3] = {b.origin[0], b.origin[1], b.origin[2] + 17.f};
    const float dx = b.nadeTarget[0] - eye[0], dy = b.nadeTarget[1] - eye[1],
                dz = b.nadeTarget[2] - eye[2];
    const float x = std::hypot(dx, dy), v = nade::kThrowSpeed, g = nade::kGravity;
    const float root = v * v * v * v - g * (g * x * x + 2.f * dz * v * v);
    if (x < 1.f || root < 0.f) {
        return;
    }
    const float low = std::atan((v * v - std::sqrt(root)) / (g * x));
    for (const float lift : {0.f, 0.2f, 0.4f}) {
        const float el = low + lift,
                    fwd[3] = {dx / x * std::cos(el), dy / x * std::cos(el), std::sin(el)};
        nade::World probe;
        probe.throwNade(world_, eye, fwd, v, time_, b.id, id);
        nade::Grenade n = probe.nades.front();
        for (float t = 0.1f; t < float(cs::nadeFuse(id)); t += nade::kStepMs / 1000.f) {
            nade::step(world_, n, nade::kStepMs);
        }
        if (std::hypot(n.pos[0] - b.nadeTarget[0], n.pos[1] - b.nadeTarget[1]) > 220.f) {
            continue;
        }
        if (id == cs::Id::HEGrenade) {
            auto close = [&](const float* p) {
                return std::hypot(p[0] - n.pos[0], p[1] - n.pos[1]) < 320.f &&
                       std::fabs(p[2] - n.pos[2]) < 200.f;
            };
            if (close(b.origin) ||
                (!freeForAll() && !dead_ && ct_ == b.ct && close(player_.origin))) {
                continue;
            }
            bool mate = false;
            for (const auto& o : bots_.bots()) {
                if (!freeForAll() && o->id != b.id && o->alive && o->ct == b.ct &&
                    close(o->origin)) {
                    mate = true;
                }
            }
            if (mate) {
                continue;
            }
        }
        nades_.throwNade(world_, eye, fwd, v, time_, b.id, id);
        if (id == cs::Id::HEGrenade) {
            --b.heNades;
        } else if (id == cs::Id::Flashbang) {
            --b.flashNades;
        } else {
            --b.smokeNades;
        }
        b.yaw = std::fmod(std::atan2(dy, dx) * 57.29578f + 360.f, 360.f);
        queueWorldSound("weapons/pinpull.wav", b.origin, 0.8f, 0.8f, 1.f, false);
        if (id == cs::Id::HEGrenade) {
            b.holdPosition(time_ + double(cs::nadeFuse(id)) + 0.3);
        }
        return;
    }
}

void Game::botLoot(bot::Bot& b) {
    b.hasLoot = false;
    if (b.knivesOnly) {
        return;
    }
    const cs::Id have = b.arsenal.inSlot(cs::Slot::Primary);
    const int worth = have == cs::Id::None ? 0 : cs::def(have).price;
    size_t best = drops_.size();
    float bd = 350.f;
    for (size_t i = 0; i < drops_.size(); ++i) {
        const WeaponDrop& d = drops_[i];
        if (d.thrown || time_ < d.pickupAt || cs::def(d.id).slot != cs::Slot::Primary ||
            cs::def(d.id).price <= worth || d.clip + d.reserve <= 0) {
            continue;
        }
        if (std::fabs(d.pos[2] - b.origin[2]) > drops::kPickupZ) {
            continue;
        }
        const float r = std::hypot(d.pos[0] - b.origin[0], d.pos[1] - b.origin[1]);
        if (r < bd) {
            bd = r;
            best = i;
        }
    }
    if (best >= drops_.size()) {
        return;
    }
    const WeaponDrop d = drops_[best];
    if (bd > drops::kPickupRange) {
        b.hasLoot = true;
        for (int k = 0; k < 3; ++k) {
            b.loot[k] = d.pos[k];
        }
        return;
    }
    drops_.erase(drops_.begin() + long(best));
    if (netOut_ && d.uid && netDrops_.size() < 64) {
        NetDrop e{true, d.uid, d.id, 0, 0, {0, 0, 0}, {0, 0, 0}, 0};
        netDrops_.push_back(e);
    }
    cs::Arsenal::Slotted old;
    if (have != cs::Id::None && b.arsenal.remove(have, &old)) {
        const float vel[3] = {0, 0, 60.f};
        spawnDrop(have, old.clip, old.reserve, b.origin, vel, b.yaw, 1.0f);
    }
    b.arsenal.give(d.id);
    b.arsenal.setAmmo(d.id, d.clip, d.reserve);
    b.arsenal.select(d.id);
    b.weapon = cs::name(d.id);
}

void Game::bots_afterTick(float dt) {
    for (const auto& bp : bots_.bots()) {
        bot::Bot& b = *bp;
        std::vector<cs::ShotEvent> shots;
        shots.swap(b.shots());
        for (const cs::ShotEvent& s : shots) {
            const float at[3] = {s.origin.x, s.origin.y, s.origin.z};
            queueShotSound(s.id, s.silenced, at);
            resolveShot(b.id, s);
        }
        if (!b.remote && b.alive && !inputLocked()) {
            botGrenades(b);
            botLoot(b);
        }
    }
    if (joinWait_ > 0.f) {
        joinWait_ -= dt;
        if (joinWait_ <= 0.f) {
            joinWait_ = 0.f;
            respawnPlayer(false);
        }
    } else if (!roundBased()) {
        for (const auto& bp : bots_.bots()) {
            if (!bp->remote && !bp->alive && time_ - bp->diedAt >= kRespawnDelay) {
                respawnBot(*bp);
            }
        }
        if (dead_ && time_ - diedAt_ >= kRespawnDelay &&
            !(active_ && phase_ == gm::Phase::MatchEnd)) {
            respawnPlayer();
        }
    }
    for (KillMsg& m : feed_) {
        m.age += 0.f;
    }
}

void Game::tick(const UserCmd& cmdIn, float dt) {
    UserCmd cmd = cmdIn;
    // Hold fire to plant and scope to defuse (use does either).
    const bool alive = !dead_ && !inputLocked();
    const bool planting = alive && (cmd.fire || cmd.use) && canPlant();
    const bool defusing = alive && (cmd.attack2 || cmd.use) && canDefuse();
    const bool useHeld = planting || defusing;
    if (useHeld) {
        // planting and defusing root you to the spot
        cmd.forwardmove = cmd.sidemove = cmd.upmove = 0;
        cmd.jump = cmd.fire = cmd.attack2 = cmd.reload = cmd.use = false;
    }
    if (dead_ || inputLocked()) {
        cmd.forwardmove = cmd.sidemove = cmd.upmove = 0;
        cmd.jump = cmd.fire = cmd.attack2 = cmd.reload = cmd.use = false;
        cmd.duck = false;
    }
    for (Target& t : targets_) {
        if (t.health <= 0 && (t.dead -= dt) <= 0) {
            t.health = 100;
        }
    }
    const float fallSpeed = -player_.velocity[2];
    const bool wasAir = !player_.onGround;
    if (const float k = playerHitSlow_.step(dt, player_.onGround); k < 1.f && !dead_) {
        pm_.scaleVelocityXY(k);
    }
    pm_.step(cmd, dt);
    {
        const float at[3] = {pm_.origin()[0], pm_.origin()[1], pm_.origin()[2]};
        if (dead_) {
            pm_.takeSounds();
        } else {
            queuePmSounds(pm_, at, true);
        }
    }
    std::memcpy(player_.origin, pm_.origin(), sizeof player_.origin);
    std::memcpy(player_.velocity, pm_.velocity(), sizeof player_.velocity);
    player_.yaw = cmd.yaw;
    player_.pitch = cmd.pitch;
    player_.onGround = pm_.onGround();
    player_.ducking = pm_.ducking();
    if (dt <= 0.f) {
        return;
    }
    if (world_.actors.size() != size_t(bots_.count()) + 1) {
        syncActors();
    }
    {
        const float h = player_.ducking ? 18.f : 36.f;
        world_.actors[0] = {
            dead_ ? Box{{0, 0, -1e6f}, {1, 1, -1e6f + 1}}
                  : Box{{player_.origin[0] - 16, player_.origin[1] - 16, player_.origin[2] - h},
                        {player_.origin[0] + 16, player_.origin[1] + 16, player_.origin[2] + h}},
            kActorPlayer};
    }
    {
        std::vector<bot::Contact> pl;
        pl.push_back({kActorPlayer,
                      ct_,
                      {player_.origin[0], player_.origin[1], player_.origin[2]},
                      {player_.velocity[0], player_.velocity[1], player_.velocity[2]},
                      player_.ducking,
                      !dead_,
                      time_ - playerShotAt_ < 0.25});
        constexpr float kTeammateSpeed = 1.0f;
        for (const auto& bp : bots_.bots()) {
            bp->speedScale = !freeForAll() && bp->ct == ct_ ? kTeammateSpeed : 1.f;
        }
        bots_.tick(world_, dt, time_, pl);
    }
    separateActors(dt);
    for (const auto& bp : bots_.bots()) {
        if (bp->remote) {
            remoteFootsteps(*bp, dt);
            continue;
        }
        if (!bp->alive) {
            bp->takeSounds();
            continue;
        }
        const float at[3] = {bp->origin[0], bp->origin[1], bp->origin[2]};
        for (const PmGlue::Sound& s : bp->takeSounds()) {
            queueWorldSound(s.name, at, s.volume, s.attenuation, float(s.pitch) / 100.f, false);
        }
    }
    bots_afterTick(dt);
    bombTick(dt, useHeld);
    modeTick(dt);
    netRoundEmit(dt);
    for (KillMsg& m : feed_) {
        m.age += dt;
    }
    while (!feed_.empty() && feed_.front().age > 6.f) {
        feed_.erase(feed_.begin());
    }

    const float eyeZ = pm_.origin()[2] + pm_.viewHeight();
    if (wasDucking_ && !player_.ducking && !cmd.duck) {
        eyeStart_ = lastEyeZ_ - eyeZ;
        eyeT_ = 0;
    }
    if (cmd.duck) {
        eyeStart_ = 0;
        eyeT_ = kStandEase;
    }
    if (eyeT_ < kStandEase) {
        eyeT_ += dt;
        float u = eyeT_ >= kStandEase ? 1.f : eyeT_ / kStandEase;
        eyeOffset_ = eyeStart_ * (1.f - u * u * (3.f - 2.f * u));
    } else {
        eyeOffset_ = 0;
    }
    wasDucking_ = player_.ducking;
    lastEyeZ_ = eyeZ;
    shake_.tick(dt);

    time_ += dt;
    if (buyTimeLeft_ > 0.f) {
        buyTimeLeft_ = buyTimeLeft_ > dt ? buyTimeLeft_ - dt : 0.f;
    }
    cs::PlayerInput in;
    if (wasAir && player_.onGround) {
        shake_.land(fallSpeed);
    }
    if (wasAir && player_.onGround && fallSpeed > 580.f) {
        const int fallDmg = int((fallSpeed - 580.f) * (100.f / 444.f) * 1.25f);
        hurt(fallDmg, false);
        if (!dead_) {
            shake_.fallDamage(float(fallDmg));
        }
    }
    in.onGround = player_.onGround;
    in.ducking = player_.ducking;
    in.speed2D = std::sqrt(player_.velocity[0] * player_.velocity[0] +
                           player_.velocity[1] * player_.velocity[1]);
    in.attack = cmd.fire;
    in.attack2 = cmd.attack2;
    in.reload = cmd.reload;
    in.viewAngles = {cmd.pitch + shake_.punchPitch(), cmd.yaw, 0};
    in.eye = {player_.origin[0], player_.origin[1], player_.origin[2] + pm_.viewHeight()};
    cs::Events ev;
    arsenal_.update(time_, in, ev);
    pickupTick(cmd.use);
    pm_.setMaxSpeed(arsenal_.maxSpeed());

    if (!ev.shots.empty()) {
        playerShotAt_ = time_;
    }
    for (const cs::ShotEvent& s : ev.shots) {
        if (netOut_ && netShots_.size() < 32) {
            NetShot ns;
            ns.weapon = s.id;
            ns.o[0] = s.origin.x;
            ns.o[1] = s.origin.y;
            ns.o[2] = s.origin.z;
            ns.f[0] = s.forward.x;
            ns.f[1] = s.forward.y;
            ns.f[2] = s.forward.z;
            netShots_.push_back(ns);
        }
        resolveShot(kActorPlayer, s);
        cs::TraceHit h;
        ShotLog L{s.id, s.origin, s.origin, 0};
        const cs::Vec3 end{s.origin.x + s.forward.x * s.distance,
                           s.origin.y + s.forward.y * s.distance,
                           s.origin.z + s.forward.z * s.distance};
        shooter_ = kActorPlayer;
        if (traceRay(s.origin, end, h)) {
            L.to = h.endPos;
        } else {
            L.to = end;
        }
        shooter_ = -1;
        shotLog_.push_back(L);
        if (shotLog_.size() > 64) {
            shotLog_.erase(shotLog_.begin());
        }
    }
    ev.shots.clear();
    throwNades(ev);
    {
        std::vector<nade::Blast> blasts;
        nades_.update(world_, time_, blasts);
        for (nade::Grenade& g : nades_.nades) {
            if (g.impact > 60.f) {
                const std::string n =
                    g.id == cs::Id::HEGrenade
                        ? std::string("weapons/he_bounce-1.wav")
                        : "weapons/grenade_hit" + std::to_string(1 + sndNext() % 3u) + ".wav";
                queueWorldSound(n, g.pos, std::min(1.f, 0.35f + g.impact / 600.f), 0.8f, 1.f,
                                false);
            }
            g.impact = 0;
        }
        smoke_.update(time_);
        for (const nade::Blast& b : blasts) {
            explodeNade(b);
            if (netOut_ && b.uid && !b.mirror && b.owner == kActorPlayer && netNades_.size() < 64) {
                NetNade n{};
                n.boom = true;
                n.id = b.id;
                n.uid = b.uid;
                for (int k = 0; k < 3; ++k) {
                    n.pos[k] = b.pos[k];
                }
                netNades_.push_back(n);
            }
        }
        for (const auto& bp : bots_.bots()) {
            bp->smoke = &smoke_;
        }
    }
    pending_.animThrow |= ev.animThrow;
    pending_.animFire |= ev.animFire;
    pending_.animReload |= ev.animReload;
    pending_.animDeploy |= ev.animDeploy;
    pending_.animIdle |= ev.animIdle;
    pending_.animSilencer |= ev.animSilencer;
    pending_.animStab |= ev.animStab;
    pending_.sfx.insert(pending_.sfx.end(), ev.sfx.begin(), ev.sfx.end());
}

void Game::ejectBrass(brass::Shell s, const float port[3], const float fwd[3], const float right[3],
                      const float up[3]) {
    brass_.eject(s, port, player_.velocity, fwd, right, up, player_.yaw);
}

void Game::ejectBrassFrom(brass::Shell s, const float port[3], const float vel[3],
                          const float fwd[3], const float right[3], const float up[3], float yaw) {
    brass_.eject(s, port, vel, fwd, right, up, yaw);
}

void Game::updateEffects(float dt) {
    updateDrops(dt);
    for (puff::Instance& p : puffs_) {
        p.age += dt;
        if (p.age <= 0.f) {
            continue;
        }
        p.vel[2] -= p.grav * dt;
        for (int i = 0; i < 3; ++i) {
            p.pos[i] += p.vel[i] * dt;
        }
    }
    puffs_.erase(std::remove_if(puffs_.begin(), puffs_.end(),
                                [](const puff::Instance& p) { return p.age >= p.life; }),
                 puffs_.end());
    {
        nadeBodies_.clear();
        for (const nade::Grenade& g : nades_.nades) {
            WeaponDrop d;
            d.id = g.id;
            d.thrown = true;
            d.yaw = g.yaw;
            d.pitch = g.pitch;
            for (int i = 0; i < 3; ++i) {
                d.pos[i] = g.pos[i];
            }
            nadeBodies_.push_back(d);
        }
        auto rnd = [this]() {
            nadeRng_ ^= nadeRng_ << 13;
            nadeRng_ ^= nadeRng_ >> 17;
            nadeRng_ ^= nadeRng_ << 5;
            return nadeRng_;
        };
        auto unit = [&rnd]() { return float(rnd() & 0xFFFF) / 65535.f; };
        for (nade::SmokeCloud& c : smoke_.clouds) {
            const double age = time_ - c.born;
            while (c.nextPuff <= time_ && c.nextPuff < c.born + nade::kSmokeLife) {
                c.nextPuff += 0.12;
                const double a = c.nextPuff - c.born;
                if (nade::Smoke::density(a) < 0.15f || nade::Smoke::radiusAt(a) < 8.f) {
                    continue;
                }
                const float r = nade::Smoke::radiusAt(a) * 0.75f * std::cbrt(unit());
                const float th = unit() * 6.2831853f, ph = std::acos(2.f * unit() - 1.f);
                const float pos[3] = {c.pos[0] + r * std::sin(ph) * std::cos(th),
                                      c.pos[1] + r * std::sin(ph) * std::sin(th),
                                      c.pos[2] + r * std::cos(ph) * 0.6f};
                const float vel[3] = {(unit() - .5f) * 8.f, (unit() - .5f) * 8.f,
                                      4.f + unit() * 6.f};
                nadePuff(pos, vel, 4.4f + unit() * 1.8f, 4.5f, true);
            }
            (void)age;
        }
    }
    brass_.update(dt, [this](const float a[3], const float b[3], brass::Hit& h) {
        const float z[3] = {0, 0, 0};
        SweepResult r = sweepWorld(world_, a, b, z, z);
        if (!r.hit && !r.startsolid) {
            return false;
        }
        h.fraction = r.startsolid ? 0.f : r.fraction;
        for (int i = 0; i < 3; ++i) {
            h.endpos[i] = r.endpos[i];
            h.normal[i] = r.normal[i];
        }
        return true;
    });
}

void Game::giveDefaultPistol() {
    const cs::Id id = ct_ ? cs::Id::USP : cs::Id::Glock18;
    arsenal_.give(id);
    arsenal_.select(id);
}

bool Game::inBuyZone() const {
    constexpr float kRadius = 450.f, kHeight = 150.f;
    if (!hasMap_ || map_.spawns().empty()) {
        return true;
    }
    const bool side = ct_ != swapSpawns_;

    std::vector<float> fl = spawnFloor_;
    if (fl.size() != map_.spawns().size()) {
        fl.clear();
        bool allHit = true;
        const float mn[3] = {-16, -16, -36}, mx[3] = {16, 16, 36};
        for (const map::Spawn& sp : map_.spawns()) {
            const float a[3] = {sp.origin[0], sp.origin[1], sp.origin[2] + 36},
                        z[3] = {a[0], a[1], a[2] - 4096};
            const SweepResult dn = sweepWorld(world_, a, z, mn, mx);
            const bool ok = dn.hit && !dn.startsolid;
            allHit = allHit && ok;
            fl.push_back(ok ? dn.endpos[2] + 1 : sp.origin[2]);
        }
        if (allHit) {
            spawnFloor_ = fl;
        }
    }
    for (size_t i = 0; i < map_.spawns().size(); ++i) {
        const map::Spawn& sp = map_.spawns()[i];
        if (sp.ct != side) {
            continue;
        }
        const float dx = player_.origin[0] - sp.origin[0], dy = player_.origin[1] - sp.origin[1];
        if (dx * dx + dy * dy <= kRadius * kRadius &&
            std::fabs(player_.origin[2] - fl[i]) <= kHeight) {
            return true;
        }
    }
    return false;
}

bool Game::weaponInReach() const {
    if (dead_) {
        return false;
    }
    for (const WeaponDrop& d : drops_) {
        const float dx = d.pos[0] - player_.origin[0], dy = d.pos[1] - player_.origin[1];
        if (time_ >= d.pickupAt && std::fabs(d.pos[2] - player_.origin[2]) <= drops::kPickupZ &&
            dx * dx + dy * dy < drops::kPickupRange * drops::kPickupRange) {
            return true;
        }
    }
    return false;
}

bool Game::changeMap(const std::string& assets, const std::string& mapName) {
    std::string err;
    navJob_.reset();
    bots_.kickAll(true);
    nav_ = nav::Graph();
    bots_.setNav(nullptr);
    spawnFloor_.clear();
    hasMap_ =
        !mapName.empty() && map_.load(assets + "maps/", mapName, &err, mdl::defaultFileReader());
    world_.boxes.clear();
    world_.mesh.clear();
    if (hasMap_) {
        for (const map::Tri& t : map_.tris()) {
            if (t.solid) {
                world_.mesh.add(t.p[0], t.p[1], t.p[2], map_.surfaceOf(t.tex));
            }
        }
        world_.mesh.build();
        SDL_Log("map %s: %zu triangles, %zu spawns", mapName.c_str(), map_.tris().size(),
                map_.spawns().size());
    } else {
        SDL_Log("map %s not loaded (%s), using the box test level", mapName.c_str(), err.c_str());
        world_.buildTestLevel();
    }
    decals_.clear();
    puffs_.clear();
    brass_.clear();
    drops_.clear();
    clearNades();
    startNavPrebuild();
    return hasMap_;
}

void Game::clipCamera(const float from[3], float to[3]) const {
    const float mn[3] = {-4, -4, -4}, mx[3] = {4, 4, 4};
    const SweepResult r = sweepMove(world_, from, to, mn, mx, -1);
    if (!r.startsolid) {
        for (int i = 0; i < 3; ++i) {
            to[i] = r.endpos[i];
        }
    }
}

std::string Game::deathSound() {
    static const char* const k[4] = {"player/die1.wav", "player/die2.wav", "player/die3.wav",
                                     "player/death6.wav"};
    return k[sndNext() % 4u];
}

void Game::killPlayer() {
    queueWorldSound(deathSound(), player_.origin, 1.f, 0.8f, 1.f, true);
    lastLoadout_ = snapshotLoadout();
    loadoutDirty_ = true;
    health_ = 0;
    dead_ = true;
    diedAt_ = time_;
    ++deaths_;
    eco_.onDeath();
    const float vel[3] = {player_.velocity[0], player_.velocity[1], player_.velocity[2]};
    dropOnDeath(arsenal_, player_.origin, player_.yaw, vel, true, &arsenal_);
}

void Game::hurt(int dmg, bool useArmor) {
    if (dmg <= 0 || dead_) {
        return;
    }
    if (!useArmor) {
        queueWorldSound(sndNext() & 1u ? "player/pl_fallpain3.wav" : "player/pl_fallpain2.wav",
                        player_.origin, 1.f, 0.8f, 1.f, true);
    }
    health_ -= useArmor ? eco_.absorb(dmg) : dmg;
    if (health_ <= 0) {
        killerId_ = 0;
        killedBy_ = KilledBy();
        killPlayer();
    }
}

void Game::damageTarget(int i, int dmg, bool reward) {
    if (i < 0 || i >= int(targets_.size()) || dmg <= 0 || targets_[i].health <= 0) {
        return;
    }
    Target& t = targets_[i];
    t.health -= dmg;
    if (t.health > 0) {
        return;
    }
    t.dead = 5.f;
    if (reward) {
        eco_.add(t.ct == ct_ ? -500 : 500);
    }
}

void Game::newRound() {
    buyTimeLeft_ = eco::kBuyTime;
}

void Game::newGame(bool ct, int bots, int botSkill) {
    bomb_ = Bomb();
    active_ = false;
    banner_.clear();
    bots_.setFreeForAll(false);
    bots_.setCombat(true);
    bots_.setWander(true);
    for (Target& t : targets_) {
        t.health = 100;
    }
    bots_.kickAll(true);
    drops_.clear();
    health_ = 100;
    playerHitSlow_.reset();
    dead_ = false;
    kills_ = deaths_ = 0;
    feed_.clear();
    killEvents_.clear();
    lastLoadout_ = Loadout();
    if (bots > 0) {
        ensureNav();
    }
    bots_.setSkill(botSkill);
    spawnIdx_[0] = spawnIdx_[1] = 0;
    swapSpawns_ = false;
    respawn(ct);
    arsenal_.reset();
    eco_.reset();
    buyTimeLeft_ = eco::kBuyTime;
    arsenal_.give(cs::Id::Knife);
    giveDefaultPistol();
    bots = std::clamp(bots, 0, bot::kMaxBots);
    const int mates = bots / 2, enemies = bots - mates;
    for (int i = 0; i < enemies; ++i) {
        addBot(!ct);
    }
    for (int i = 0; i < mates; ++i) {
        addBot(ct);
    }
}

void Game::separateActors(float dt) {
    if (dt <= 0.f) {
        return;
    }
    constexpr float kMinDist = 32.f;
    constexpr float kMaxPush = 420.f;

    struct A {
        float* o;
        bool duck;
        bot::Bot* b;
    };

    std::vector<A> a;
    if (!dead_) {
        a.push_back({player_.origin, player_.ducking, nullptr});
    }
    for (const auto& bp : bots_.bots()) {
        if (bp->alive) {
            a.push_back({bp->origin, bp->ducking, bp.get()});
        }
    }
    float push[64][2] = {};
    const size_t n = std::min<size_t>(a.size(), 64);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            const float hi = a[i].duck ? 18.f : 36.f, hj = a[j].duck ? 18.f : 36.f;
            if (std::fabs(a[i].o[2] - a[j].o[2]) >= hi + hj) {
                continue;
            }
            float dx = a[j].o[0] - a[i].o[0], dy = a[j].o[1] - a[i].o[1];
            float d = std::sqrt(dx * dx + dy * dy);
            if (d >= kMinDist) {
                continue;
            }
            if (d < 0.01f) {
                const float ang = float(i * 7 + j * 13);
                dx = std::cos(ang);
                dy = std::sin(ang);
                d = 0.f;
            } else {
                dx /= d;
                dy /= d;
            }
            const float pen = std::min(kMinDist - d, kMaxPush * dt);
            const bool iFixed = a[i].b && a[i].b->remote, jFixed = a[j].b && a[j].b->remote;
            float wi = jFixed ? 1.f : iFixed ? 0.f : 0.5f, wj = iFixed ? 1.f : jFixed ? 0.f : 0.5f;

            if (!a[i].b && a[j].b && !jFixed) {
                wi = 0.15f;
                wj = 0.85f;
            } else if (!a[j].b && a[i].b && !iFixed) {
                wi = 0.85f;
                wj = 0.15f;
            }
            push[i][0] -= dx * pen * wi;
            push[i][1] -= dy * pen * wi;
            push[j][0] += dx * pen * wj;
            push[j][1] += dy * pen * wj;
        }
    }
    bool moved = false;
    for (size_t i = 0; i < n; ++i) {
        if (push[i][0] == 0.f && push[i][1] == 0.f) {
            continue;
        }
        moved = true;
        if (a[i].b) {
            a[i].b->nudge(world_, push[i][0], push[i][1]);
            continue;
        }
        const float h = player_.ducking ? 18.f : 36.f;
        const float mn[3] = {-16.f, -16.f, -h}, mx[3] = {16.f, 16.f, h};
        const float e[3] = {player_.origin[0] + push[i][0], player_.origin[1] + push[i][1],
                            player_.origin[2]};
        SweepResult r = sweepWorld(world_, player_.origin, e, mn, mx);
        if (r.allsolid) {
            continue;
        }
        player_.origin[0] = r.endpos[0];
        player_.origin[1] = r.endpos[1];
        pm_.setOrigin(player_.origin[0], player_.origin[1], player_.origin[2]);
    }
    if (moved) {
        syncActors();
    }
}

void Game::syncActors() {
    world_.actors.clear();
    const float h = player_.ducking ? 18.f : 36.f;
    world_.actors.push_back(
        {Box{{player_.origin[0] - 16, player_.origin[1] - 16, player_.origin[2] - h},
             {player_.origin[0] + 16, player_.origin[1] + 16, player_.origin[2] + h}},
         kActorPlayer});
    bots_.appendBoxes(world_.actors);
}

bool Game::findSpawn(bool ct, float o[3], float& yaw, int skipActor) {
    struct Base {
        float p[3];
        float yaw;
    };

    std::vector<Base> list;
    if (hasMap_) {
        const bool spawnSide = ct != swapSpawns_;
        for (const map::Spawn& sp : map_.spawns()) {
            if (sp.ct == spawnSide) {
                list.push_back({{sp.origin[0], sp.origin[1], sp.origin[2]}, sp.yaw});
            }
        }
        if (list.empty()) {
            for (const map::Spawn& sp : map_.spawns()) {
                list.push_back({{sp.origin[0], sp.origin[1], sp.origin[2]}, sp.yaw});
            }
        }
    }
    if (list.empty()) {
        list.push_back({{0.f, 0.f, 40.f}, 0.f});
    }
    static const float ring[][2] = {{0, 0},    {40, 0},    {-40, 0},   {0, 40},    {0, -40},
                                    {40, 40},  {-40, 40},  {40, -40},  {-40, -40}, {80, 0},
                                    {-80, 0},  {0, 80},    {0, -80},   {80, 80},   {-80, 80},
                                    {80, -80}, {-80, -80}, {120, 0},   {-120, 0},  {0, 120},
                                    {0, -120}, {120, 60},  {-120, 60}, {60, 120},  {-60, -120}};
    const int nr = int(sizeof ring / sizeof ring[0]);
    const float mn[3] = {-16, -16, -36}, mx[3] = {16, 16, 36};
    const size_t start = size_t(spawnIdx_[ct]);
    syncActors();
    auto taken = [&](const float* p) {
        for (const ActorBox& ab : world_.actors) {
            if (ab.id == skipActor || (ab.id == kActorPlayer && dead_)) {
                continue;
            }
            if (p[0] + 16 > ab.box.mn[0] && p[0] - 16 < ab.box.mx[0] && p[1] + 16 > ab.box.mn[1] &&
                p[1] - 16 < ab.box.mx[1] && p[2] + 36 > ab.box.mn[2] && p[2] - 36 < ab.box.mx[2]) {
                return true;
            }
        }
        return false;
    };
    for (int k = 0; k < nr * int(list.size()); ++k) {
        const Base& b = list[(start + size_t(k)) % list.size()];
        const float* off = ring[k / int(list.size())];
        const float a[3] = {b.p[0] + off[0], b.p[1] + off[1], b.p[2] + 36},
                    z[3] = {a[0], a[1], a[2] - 4096};
        const float home[3] = {b.p[0], b.p[1], b.p[2] + 36};
        if ((off[0] != 0 || off[1] != 0) && sweepWorld(world_, home, a, mn, mx).hit) {
            continue; // never step through a wall to find a free spot
        }
        SweepResult dn = sweepWorld(world_, a, z, mn, mx);
        if (dn.startsolid || !dn.hit) {
            continue;
        }
        const float p[3] = {dn.endpos[0], dn.endpos[1], dn.endpos[2] + 1};
        if (taken(p) || sweepMove(world_, p, p, mn, mx, skipActor).startsolid) {
            continue;
        }
        spawnIdx_[ct] = int(start) + k + 1;
        o[0] = p[0];
        o[1] = p[1];
        o[2] = p[2];
        yaw = b.yaw;
        return true;
    }
    return false;
}

struct Game::NavJob {
    PmWorld world;
    float mins[3] = {}, maxs[3] = {};
    std::vector<std::array<float, 3>> seeds;
    std::vector<uint8_t> meshData;
    float meshScale = 1.f, meshOff[3] = {};
    std::string cache;
    nav::Graph graph;
    bool fromCache = false, meshTried = false, meshOk = false;
    double ms = 0;
    SDL_Thread* th = nullptr;

    ~NavJob() {
        if (th) {
            SDL_WaitThread(th, nullptr);
        }
    }

    static int SDLCALL run(void* p) {
        NavJob& j = *static_cast<NavJob*>(p);
        const Uint64 t0 = SDL_GetTicks();
        if (!j.cache.empty()) {
            size_t n = 0;
            void* d = SDL_LoadFile(j.cache.c_str(), &n);
            if (d) {
                const std::vector<uint8_t> b(static_cast<const uint8_t*>(d),
                                             static_cast<const uint8_t*>(d) + n);
                SDL_free(d);
                j.fromCache = j.graph.deserialize(b);
            }
        }
        if (!j.fromCache) {
            j.graph = nav::Graph();
            j.graph.build(j.world, j.mins, j.maxs, j.seeds);
            if (j.graph.ready() && !j.cache.empty()) {
                const std::vector<uint8_t> b = j.graph.serialize();
                SDL_SaveFile(j.cache.c_str(), b.data(), b.size());
            }
        }
        if (j.graph.ready() && !j.meshData.empty()) {
            j.meshTried = true;
            j.meshOk = j.graph.applyMesh(j.meshData, j.meshScale, j.meshOff);
        }
        j.ms = double(SDL_GetTicks() - t0);
        return 0;
    }
};

void Game::startNavPrebuild() {
    navJob_.reset();
    if (!hasMap_ || nav_.ready()) {
        return;
    }
    auto j = std::make_shared<NavJob>();
    j->world = world_;
    j->world.actors.clear();
    for (int k = 0; k < 3; ++k) {
        j->mins[k] = map_.mins()[k];
        j->maxs[k] = map_.maxs()[k];
        j->meshOff[k] = map_.navOffset()[k];
    }
    for (const map::Spawn& sp : map_.spawns()) {
        j->seeds.push_back({sp.origin[0], sp.origin[1], sp.origin[2]});
    }
    j->meshData = map_.navData();
    j->meshScale = map_.navScale();
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](const void* p, size_t n) {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; ++i) {
            h ^= b[i];
            h *= 1099511628211ull;
        }
    };
    const uint32_t kNavVersion = 1;
    mix(&kNavVersion, 4);
    mix(j->mins, sizeof j->mins);
    mix(j->maxs, sizeof j->maxs);
    for (const auto& s : j->seeds) {
        mix(s.data(), sizeof(float) * 3);
    }
    for (const map::Tri& t : map_.tris()) {
        if (t.solid) {
            mix(t.p, sizeof t.p);
        }
    }
    char* dir = SDL_GetPrefPath("cs16", "cs16_sdl3");
    if (dir) {
        char name[48];
        std::snprintf(name, sizeof name, "nav_%016llx.bin", (unsigned long long)h);
        j->cache = std::string(dir) + name;
        SDL_free(dir);
    }
    j->th = SDL_CreateThread(NavJob::run, "nav", j.get());
    navJob_ = j;
}

void Game::ensureNav() {
    if (!hasMap_ || nav_.ready()) {
        bots_.setNav(nav_.ready() ? &nav_ : nullptr);
        return;
    }
    if (!navJob_) {
        startNavPrebuild();
    }
    if (navJob_) {
        NavJob& j = *navJob_;
        if (j.th) {
            SDL_WaitThread(j.th, nullptr);
            j.th = nullptr;
        } else {
            NavJob::run(&j);
        }
        nav_ = std::move(j.graph);
        SDL_Log("nav: %d nodes, %d edges, %s in %.0f ms", nav_.count(), nav_.edgeCount(),
                j.fromCache ? "loaded from the cache" : "built", j.ms);
        if (j.meshTried) {
            if (j.meshOk) {
                SDL_Log("nav: mesh applied, %d hiding spots", int(nav_.spots().size()));
            } else {
                SDL_Log("nav: the .nav file could not be read");
            }
        }
        navJob_.reset();
    }
    {
        double sum[2][3] = {{0, 0, 0}, {0, 0, 0}};
        int cnt[2] = {0, 0};
        for (const map::Spawn& sp : map_.spawns()) {
            const int s = sp.ct ? 1 : 0;
            for (int k = 0; k < 3; ++k) {
                sum[s][k] += sp.origin[k];
            }
            ++cnt[s];
        }
        if (cnt[0] && cnt[1]) {
            float t[3], c[3];
            for (int k = 0; k < 3; ++k) {
                t[k] = float(sum[0][k] / cnt[0]);
                c[k] = float(sum[1][k] / cnt[1]);
            }
            bots_.setBases(t, c);
        }
    }
    bots_.setNav(nav_.ready() ? &nav_ : nullptr);
}

bot::Bot* Game::addBot(bool ct, int skill, const std::string& name) {
    if (noBots_) {
        return nullptr;
    }
    ensureNav();
    syncActors();
    bot::Bot* b = bots_.add(
        world_, [this](bool c, float o[3], float& y) { return findSpawn(c, o, y, -1); }, ct, skill,
        name);
    if (b) {
        syncActors();
    } else {
        SDL_Log("bot_add: no free spawn spot or too many bots (max %d)", bot::kMaxBots);
    }
    return b;
}

bot::Bot* Game::addRemote(bool ct, const std::string& name, int model) {
    syncActors();
    bot::Bot* b = bots_.add(
        world_, [this](bool c, float o[3], float& y) { return findSpawn(c, o, y, -1); }, ct, -1,
        name);
    if (!b) {
        return nullptr;
    }
    b->remote = true;
    b->model = std::clamp(model, 0, 7);
    b->knivesOnly = true;
    syncActors();
    return b;
}

void Game::layDownRemote(bot::Bot& b) {
    if (!b.alive) {
        return;
    }
    b.alive = false;
    b.health = 0;
    ++b.deaths;
    b.diedAt = time_;
    for (int k = 0; k < 3; ++k) {
        b.velocity[k] = 0;
    }
    syncActors();
}

void Game::remoteFootsteps(bot::Bot& b, float dt) {
    if (!b.alive) {
        b.stepTimer = 0;
        b.airFallSpeed = 0;
        b.stepWasGround = true;
        return;
    }
    if (b.stepTimer > 0.f) {
        b.stepTimer -= dt;
    }
    const float* v = b.velocity;
    const float speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const bool jumped = b.stepWasGround && !b.onGround && v[2] > 100.f && speed >= 150.f;
    const bool landed = !b.stepWasGround && b.onGround && b.airFallSpeed >= 350.f;
    const float fall = b.airFallSpeed;
    b.stepWasGround = b.onGround;
    if (b.onGround) {
        b.airFallSpeed = 0;
    } else {
        b.airFallSpeed = std::max(b.airFallSpeed, -v[2]);
    }

    const bool walking = b.onGround && speed > 150.f && b.stepTimer <= 0.f;
    if (!jumped && !landed && !walking) {
        return;
    }

    const char t =
        world_.mesh.surfaceBelow(b.origin[0], b.origin[1], b.origin[2], b.origin[2] - 64.f);
    const char* base = "step";
    float vol = 0.5f;
    switch (t) {
    case 'M': base = "metal"; break;
    case 'D':
        base = "dirt";
        vol = 0.55f;
        break;
    case 'V':
        base = "duct";
        vol = 0.7f;
        break;
    case 'G': base = "grate"; break;
    case 'T': base = "tile"; break;
    case 'S': base = "slosh"; break;
    case 'N': base = "snow"; break;
    default: break;
    }
    if (jumped) {
        vol = 1.f;
    } else if (landed) {
        vol = fall > 580.f ? 1.f : 0.85f;
    } else if (b.ducking) {
        vol *= 0.35f;
    }

    b.stepLeft = !b.stepLeft;
    const int n = 1 + int(sndNext() & 1u) * 2 + (b.stepLeft ? 1 : 0);
    queueWorldSound("player/pl_" + std::string(base) + std::to_string(n) + ".wav", b.origin, vol,
                    0.8f, 1.f, false);
    b.stepTimer = b.ducking ? 0.4f : 0.3f;
}

void Game::setRemoteState(int id, const float origin[3], const float vel[3], float yaw, float pitch,
                          bool ducking, bool onGround, const std::string& weapon, bool alive) {
    bot::Bot* b = bots_.byId(id);
    if (!b || !b->remote) {
        return;
    }
    if (!alive) {
        layDownRemote(*b);
        return;
    }
    if (!b->alive) {
        if (time_ - b->diedAt < 0.75) {
            return;
        }
        b->spawn(origin, yaw);
    }
    b->setRemoteState(origin, vel, yaw, pitch, ducking, onGround, weapon);
}

bool Game::netHitMe(int attackerActor, float dmg, int hitgroup, cs::Id weapon) {
    const bot::Bot* ab = bots_.byId(attackerActor);
    if (!ab || !ab->remote || !ab->alive || !(dmg > 0.f && dmg < 1000.f) || inputLocked()) {
        return false;
    }
    if (int(weapon) <= 0 || int(weapon) >= int(cs::Id::Count)) {
        return false;
    }
    return damage(attackerActor, kActorPlayer, dmg, hitgroup, weapon);
}

void Game::netKill(int killerActor, int victimActor, cs::Id weapon, bool headshot) {
    bot::Bot* vb = bots_.byId(victimActor);
    if (!vb || !vb->remote) {
        return;
    }
    layDownRemote(*vb);
    if (headshot && killerActor == kActorPlayer) {
        queueWorldSound("player/headshot.wav", player_.origin, 1.f, 0.4f, 1.f, true);
    }
    bot::Bot* kb = killerActor > 0 ? bots_.byId(killerActor) : nullptr;
    const bool killerYou = killerActor == kActorPlayer;
    if (killerYou) {
        ++kills_;
        eco_.onKill(weapon);
    } else if (kb) {
        ++kb->kills;
        kb->eco.onKill(weapon);
    }
    const std::string an = killerYou ? "You" : kb ? kb->name : "World";
    feed_.push_back(
        {an + " killed " + vb->name + " [" + cs::name(weapon) + (headshot ? ", headshot]" : "]"),
         0.f, killerYou, false});
    killEvents_.push_back({killerYou ? playerName_
                           : kb      ? kb->name
                                     : std::string("World"),
                           vb->name, cs::name(weapon), headshot,
                           killerYou ? ct_
                           : kb      ? kb->ct
                                     : false,
                           vb->ct, killerYou, false});
    if (killEvents_.size() > 32) {
        killEvents_.erase(killEvents_.begin());
    }
    if (feed_.size() > 5) {
        feed_.erase(feed_.begin());
    }
}

void Game::setRemoteVitals(int id, int health, int armor, bool helmet, int clip, int reserve,
                           bool noAmmo, int fov, bool reloading) {
    bot::Bot* b = bots_.byId(id);
    if (!b || !b->remote) {
        return;
    }
    b->net = {health, armor, clip, reserve, fov, helmet, noAmmo, reloading};
}

void Game::remoteShot(int actor, cs::Id weapon, const float origin[3], const float fwd[3]) {
    bot::Bot* b = bots_.byId(actor);
    if (!b || !b->remote || !b->alive) {
        return;
    }
    ++b->shotsFired;
    if (int(weapon) > 0 && int(weapon) < int(cs::Id::Count)) {
        queueShotSound(weapon, false, origin);
    }
    if (weapon == cs::Id::Knife || int(weapon) <= 0 || int(weapon) >= int(cs::Id::Count)) {
        return;
    }
    const float l = std::sqrt(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    if (l < 1e-3f) {
        return;
    }
    muzzleSmoke(actor, weapon, false, origin, fwd);
    const cs::Vec3 a{origin[0], origin[1], origin[2]},
        e{origin[0] + fwd[0] / l * 8192.f, origin[1] + fwd[1] / l * 8192.f,
          origin[2] + fwd[2] / l * 8192.f};
    shooter_ = actor;
    cs::TraceHit t;
    if (traceRay(a, e, t)) {
        addImpactDecal(a, e, t);
    }
    shooter_ = -1;
}

void Game::removeRemote(int id) {
    if (bots_.kickById(id)) {
        syncActors();
    }
}

void Game::respawn(bool ct) {
    ct_ = ct;
    health_ = 100;
    playerHitSlow_.reset();
    newRound();
    brass_.clear();
    puffs_.clear();
    clearNades();
    float o[3] = {0, 0, 40};
    float yaw = 0;
    syncActors();
    bool found = false;
    if (hasMap_ && map_.spawns().empty()) {
        o[0] = (map_.mins()[0] + map_.maxs()[0]) * 0.5f;
        o[1] = (map_.mins()[1] + map_.maxs()[1]) * 0.5f;
        o[2] = map_.maxs()[2] + 40;
        found = true;
    }
    if (!hasMap_) {
        const float mn[3] = {-16, -16, -36}, mx[3] = {16, 16, 36};
        found = !sweepMove(world_, o, o, mn, mx, kActorPlayer).startsolid;
    }
    if (!found) {
        found = findSpawn(ct, o, yaw, kActorPlayer);
    }
    if (!found) {
        SDL_Log("respawn: no free spawn spot, using %.0f %.0f %.0f", o[0], o[1], o[2]);
    }
    placePlayerAt(o, yaw);
}

void Game::placePlayerAt(const float o[3], float yaw) {
    pm_.setOrigin(o[0], o[1], o[2]);
    eyeOffset_ = eyeStart_ = 0;
    eyeT_ = kStandEase;
    spawnYaw_ = yaw;
    spawnYawPending_ = true;
}

void Game::clearNades() {
    nades_.clear();
    smoke_.clear();
    nadeBodies_.clear();
    flashHold_ = flashEnd_ = 0;
}

bool Game::nadeLos(const float a[3], const float b[3]) const {
    const float z[3] = {0, 0, 0};
    const SweepResult r = sweepWorld(world_, a, b, z, z);
    return !r.startsolid && !r.hit;
}

void Game::nadePuff(const float pos[3], const float vel[3], float scale, float life, bool dark,
                    int fire, float delay, int variant) {
    nadeRng_ ^= nadeRng_ << 13;
    nadeRng_ ^= nadeRng_ >> 17;
    nadeRng_ ^= nadeRng_ << 5;
    puff::Instance p;
    for (int i = 0; i < 3; ++i) {
        p.pos[i] = pos[i];
        p.vel[i] = vel[i];
    }
    p.age = -delay;
    // Default sprite: black smoke for dark puffs (smoke grenade / explosion smoke), wall puff otherwise.
    p.variant = variant >= 0 ? variant
                : dark       ? puff::kSmoke + int((nadeRng_ >> 8) % puff::kSmokeVariants)
                             : puff::kWall + int((nadeRng_ >> 8) % puff::kWallVariants);
    p.scale = scale;
    p.life = life;
    p.dark = dark;
    p.fire = fire;
    if (puffs_.size() >= size_t(puff::kMaxInstances)) {
        puffs_.erase(puffs_.begin());
    }
    puffs_.push_back(p);
}

void Game::throwNades(const cs::Events& ev) {
    for (const cs::ThrowEvent& t : ev.throws) {
        const float eye[3] = {t.origin.x, t.origin.y, t.origin.z},
                    fwd[3] = {t.forward.x, t.forward.y, t.forward.z};
        unsigned uid = 0;
        if (netOut_) {
            uid = (unsigned(netId_ + 1) << 20) | (++nadeSeq_ & 0xFFFFFu);
            if (netNades_.size() < 64) {
                NetNade n{};
                n.boom = false;
                n.id = t.id;
                n.uid = uid;
                n.drop = t.drop;
                n.age = float(std::max(0.0, time_ - t.born));
                for (int k = 0; k < 3; ++k) {
                    n.pos[k] = eye[k];
                    n.fwd[k] = fwd[k];
                }
                netNades_.push_back(n);
            }
        }
        nades_.throwNade(world_, eye, fwd, t.drop ? 0.f : nade::throwSpeedFor(fwd), t.born, kActorPlayer,
                         t.id, uid);
    }
}

bool Game::teamBlocks(int attacker, int victim) {
    if (attacker == victim) {
        return false;
    }
    const bot::Bot* vb = victim == kActorPlayer ? nullptr : bots_.byId(victim);
    const bot::Bot* ab = attacker == kActorPlayer ? nullptr : bots_.byId(attacker);
    const bool vct = victim == kActorPlayer ? ct_ : (vb ? vb->ct : false);
    const bool act = attacker == kActorPlayer ? ct_ : (ab ? ab->ct : !vct);
    return vct == act && !freeForAll() && !(active_ && cfg_.friendlyFire);
}

void Game::netNadeIn(int actor, const NetNade& n, float delaySec) {
    bot::Bot* b = bots_.byId(actor);
    if (!b || !b->remote || !n.uid) {
        return;
    }
    if (n.id != cs::Id::HEGrenade && n.id != cs::Id::Flashbang && n.id != cs::Id::Smoke) {
        return;
    }
    const float delay = std::clamp(delaySec, 0.f, 1.5f);
    if (!n.boom) {
        for (const nade::Grenade& g : nades_.nades) {
            if (g.uid == n.uid) {
                return;
            }
        }
        const float len =
            std::sqrt(n.fwd[0] * n.fwd[0] + n.fwd[1] * n.fwd[1] + n.fwd[2] * n.fwd[2]);
        if (len < 1e-3f) {
            return;
        }
        const float fwd[3] = {n.fwd[0] / len, n.fwd[1] / len, n.fwd[2] / len};
        nades_.throwNade(world_, n.pos, fwd, n.drop ? 0.f : nade::throwSpeedFor(fwd),
                         time_ - double(std::clamp(n.age, 0.f, 10.f)) - double(delay), actor, n.id,
                         n.uid, true, delay * 1000.f);
    } else {
        nade::Grenade g;
        if (!nades_.take(n.uid, g)) {
            return;
        }
        nade::Blast bl;
        for (int k = 0; k < 3; ++k) {
            bl.pos[k] = n.pos[k];
        }
        bl.owner = actor;
        bl.id = g.id;
        bl.uid = n.uid;
        bl.mirror = true;
        explodeNade(bl);
    }
}

void Game::emitNoise(const float pos[3], float radius, int actor) {
    int srcCt = -1;
    if (actor == kActorPlayer) {
        srcCt = ct_ ? 1 : 0;
    } else if (const bot::Bot* sb = bots_.byId(actor)) {
        srcCt = sb->ct ? 1 : 0;
    }
    bots_.broadcastNoise(pos, radius, srcCt, actor, time_);
}

void Game::explodeNade(const nade::Blast& b) {
    auto unit = [this]() {
        nadeRng_ ^= nadeRng_ << 13;
        nadeRng_ ^= nadeRng_ >> 17;
        nadeRng_ ^= nadeRng_ << 5;
        return float(nadeRng_ & 0xFFFF) / 65535.f;
    };
    {
        const char* n =
            b.id == cs::Id::Smoke ? "weapons/sg_explode.wav"
            : b.id == cs::Id::Flashbang
                ? (sndNext() & 1u ? "weapons/flashbang-1.wav" : "weapons/flashbang-2.wav")
                : (sndNext() & 1u ? "weapons/hegrenade-1.wav" : "weapons/hegrenade-2.wav");
        queueWorldSound(n, b.pos, 1.f, 0.4f, 1.f, false);
        emitNoise(b.pos, b.id == cs::Id::Smoke ? 600.f : b.id == cs::Id::Flashbang ? 900.f : 1600.f,
                  b.owner);
    }
    if (b.id == cs::Id::Smoke) {
        smoke_.add(b.pos, time_, b.owner);
        for (int i = 0; i < 18; ++i) {
            const float v[3] = {(unit() - .5f) * 160.f, (unit() - .5f) * 160.f, unit() * 60.f};
            nadePuff(b.pos, v, 3.f + unit(), 3.5f, true);
        }
        return;
    }
    if (b.id == cs::Id::Flashbang) {
        // Bright burst: additive smokepuff cloud, sparks thrown outward, then grey wisps that linger.
        {
            const float z[3] = {0, 0, 0};
            nadePuff(b.pos, z, 3.f, 0.35f, false, 3, 0.f, puff::kSmokePuff);
        }
        for (int i = 0; i < 6; ++i) {
            const float v[3] = {(unit() - .5f) * 200.f, (unit() - .5f) * 200.f, unit() * 100.f};
            nadePuff(b.pos, v, 1.6f + unit() * 0.8f, 0.5f + unit() * 0.2f, false, 0, 0.f,
                     puff::kSmokePuff);
        }
        for (int i = 0; i < 8; ++i) {
            const float v[3] = {(unit() - .5f) * 260.f, (unit() - .5f) * 260.f, unit() * 160.f - 30.f};
            nadePuff(b.pos, v, 0.5f + unit() * 0.4f, 0.25f + unit() * 0.2f, false, 3, 0.f,
                     puff::kSpark);
        }
        for (int i = 0; i < 3; ++i) {
            const float v[3] = {(unit() - .5f) * 30.f, (unit() - .5f) * 30.f, 6.f + unit() * 8.f};
            nadePuff(b.pos, v, 2.2f + unit(), 1.8f + unit() * 0.6f, true, 0, 0.15f + unit() * 0.1f,
                     puff::kGasPuff);
        }
        auto blind = [&](const float eye[3], float yaw, float pitch, double& holdOut,
                         double& endOut) {
            const nade::FlashResult f =
                nade::flashExposure(b.pos, eye, yaw, pitch, nadeLos(b.pos, eye));
            if (!f.hit()) {
                return;
            }
            holdOut = std::max(holdOut, time_ + double(f.hold));
            endOut = std::max(endOut, time_ + double(f.total));
        };
        if (!dead_) {
            const float eye[3] = {player_.origin[0], player_.origin[1],
                                  player_.origin[2] + pm_.viewHeight()};
            blind(eye, player_.yaw, player_.pitch, flashHold_, flashEnd_);
        }
        for (const auto& bp : bots_.bots()) {
            bot::Bot& bt = *bp;
            if (!bt.alive) {
                continue;
            }
            const float eye[3] = {bt.origin[0], bt.origin[1],
                                  bt.origin[2] + (bt.ducking ? 12.f : 17.f)};
            double hold = bt.blindUntil, end = 0;
            blind(eye, bt.yaw, bt.pitch, hold, end);
            bt.blindUntil = hold;
        }
        return;
    }

    blastPos_[0] = b.pos[0];
    blastPos_[1] = b.pos[1];
    blastPos_[2] = b.pos[2];
    blastAt_ = time_;
    {
        const float up[3] = {b.pos[0], b.pos[1], b.pos[2] + 14.f};
        const float z[3] = {0, 0, 0};
        // CS 1.6 HE: the fexplo fireball, two more explosion layers (fexplo1 / eexplo) around it,
        // then black smoke rising as the fire dies. Sprites play additively as authored (fire kind 3).
        nadePuff(up, z, 6.f, 1.5f, false, 3, 0.f, puff::kFireBig);
        for (int i = 0; i < 4; ++i) {
            const float p[3] = {up[0] + (unit() - .5f) * 60.f, up[1] + (unit() - .5f) * 60.f,
                                up[2] + unit() * 40.f};
            nadePuff(p, z, 3.6f + unit() * 1.6f, 1.0f + unit() * 0.5f, false, 3,
                     0.06f + 0.08f * float(i), (i & 1) ? puff::kFire2 : puff::kFire1);
        }
        for (int i = 0; i < 9; ++i) {
            const float th = unit() * 6.2831853f, sp = 15.f + unit() * 60.f;
            const float v[3] = {std::cos(th) * sp, std::sin(th) * sp, 25.f + unit() * 45.f};
            const float p[3] = {up[0] + (unit() - .5f) * 60.f, up[1] + (unit() - .5f) * 60.f,
                                up[2] + unit() * 30.f};
            nadePuff(p, v, 3.2f + unit() * 1.6f, 2.6f + unit() * 1.2f, true, 0,
                     0.3f + unit() * 0.35f);
        }
    }
    auto reaches = [&](const float body[3]) {
        const float head[3] = {body[0], body[1], body[2] + 20.f};
        return nadeLos(b.pos, body) || nadeLos(b.pos, head);
    };

    if (!dead_) {
        const float d = std::sqrt((b.pos[0] - player_.origin[0]) * (b.pos[0] - player_.origin[0]) +
                                  (b.pos[1] - player_.origin[1]) * (b.pos[1] - player_.origin[1]) +
                                  (b.pos[2] - player_.origin[2]) * (b.pos[2] - player_.origin[2]));
        shake_.blast(d, 700.f, 14.f, 30.f, 1.2f, player_.onGround);
    }
    if (!dead_ && !teamBlocks(b.owner, kActorPlayer)) {
        const float c[3] = {player_.origin[0], player_.origin[1], player_.origin[2]};
        const nade::BlastHit h = nade::blastOnBody(b.pos, c);
        if (h.hit && reaches(c)) {
            damage(b.owner, kActorPlayer, h.damage, 0, cs::Id::HEGrenade);
            if (!dead_) {
                float dv[3];
                nade::blastImpulse(h, dv);
                pm_.addVelocity(dv);
            }
        }
    }
    std::vector<int> ids;
    for (const auto& bp : bots_.bots()) {
        if (bp->alive && !bp->remote) {
            ids.push_back(bp->id);
        }
    }
    for (int id : ids) {
        bot::Bot* bt = bots_.byId(id);
        if (!bt || !bt->alive || teamBlocks(b.owner, id)) {
            continue;
        }
        const float c[3] = {bt->origin[0], bt->origin[1], bt->origin[2]};
        const nade::BlastHit h = nade::blastOnBody(b.pos, c);
        if (!h.hit || !reaches(c)) {
            continue;
        }
        damage(b.owner, id, h.damage, 0, cs::Id::HEGrenade);
        bt = bots_.byId(id);
        if (bt && bt->alive) {
            float dv[3];
            nade::blastImpulse(h, dv);
            bt->knock(dv);
        }
    }
    for (int i = 0; i < int(targets_.size()); ++i) {
        if (targets_[i].health <= 0) {
            continue;
        }
        const nade::BlastHit h = nade::blastOnBody(b.pos, targets_[i].pos);
        if (h.hit && reaches(targets_[i].pos)) {
            damageTarget(i, int(std::ceil(h.damage)), b.owner == kActorPlayer);
        }
    }
}

float Game::flashAmount() const {
    if (time_ >= flashEnd_) {
        return 0.f;
    }
    if (time_ <= flashHold_) {
        return 1.f;
    }
    return float((flashEnd_ - time_) / std::max(flashEnd_ - flashHold_, 1e-3));
}

float Game::smokeAmount() const {
    const float eye[3] = {player_.origin[0], player_.origin[1],
                          player_.origin[2] + pm_.viewHeight()};
    return std::min(1.f, smoke_.thicknessAt(eye) * 0.9f);
}

cs::Events Game::takeEvents() {
    cs::Events e = std::move(pending_);
    pending_ = cs::Events();
    return e;
}

void Game::onCommand(const std::string& cmd) {

    if (cmd == "slot1") {
        arsenal_.selectSlot(1);
    } else if (cmd == "slot2") {
        arsenal_.selectSlot(2);
    } else if (cmd == "slot3") {
        arsenal_.selectSlot(3);
    } else if (cmd == "slot4") {
        arsenal_.selectSlot(4);
    } else if (cmd == "nade_he") {
        arsenal_.select(cs::Id::HEGrenade);
    } else if (cmd == "nade_flash") {
        arsenal_.select(cs::Id::Flashbang);
    } else if (cmd == "nade_smoke") {
        arsenal_.select(cs::Id::Smoke);
    } else if (cmd.rfind("give ", 0) == 0 || cmd.rfind("weapon ", 0) == 0) {
        cs::Id id = cs::idFromName(cmd.substr(cmd.find(' ') + 1).c_str());
        if (id != cs::Id::None) {
            arsenal_.give(id);
        } else {
            SDL_Log("unknown weapon: %s", cmd.c_str());
        }
    } else if (doBuy(cmd)) {
    } else if (cmd.rfind("bot_", 0) == 0) {
        doBotCommand(cmd);
    } else if (cmd == "drop") {
        dropWeapon();
    } else if (cmd == "pickup") {
        pickupWeapon(true);
    } else if (cmd == "respawn" || cmd == "spawn_t") {
        respawn(false);
    } else if (cmd == "spawn_ct") {
        respawn(true);
    } else {
        SDL_Log("command: %s", cmd.c_str());
    }
}

bool Game::doBuy(const std::string& cmd) {
    auto arg = [&](size_t n) { return cmd.size() > n ? cmd.substr(n) : std::string(); };
    eco::Result r = eco::Result::Unknown;
    if (cmd == "savebuy") {
        favorite_ = snapshotLoadout();
        loadoutDirty_ = true;
        SDL_Log("favorite loadout saved: %s", describeLoadout(favorite_).c_str());
        return true;
    }
    if (cmd == "autobuy_toggle") {
        autoBuy_ = !autoBuy_;
        loadoutDirty_ = true;
        return true;
    }
    if (cmd == "rebuy" || cmd == "autobuy") {
        const Loadout& l = cmd == "rebuy" ? lastLoadout_ : favorite_;
        if (!inBuyZone()) {
            lastBuy_ = eco::Result::NotInBase;
        } else if (buyTimeLeft_ <= 0.f) {
            lastBuy_ = eco::Result::BuyTimeOver;
        } else if (!l.valid) {
            lastBuy_ = eco::Result::Unknown;
        } else {
            lastBuy_ = buyLoadout(l);
        }
        ++buySerial_;
        return true;
    }
    const bool purchase = cmd.rfind("buy", 0) == 0 || cmd == "primammo" || cmd == "secammo" ||
                          cmd == "vest" || cmd == "vesthelm" || cmd == "defuser" || cmd == "nvgs";
    if (purchase && !inBuyZone()) {
        lastBuy_ = eco::Result::NotInBase;
        ++buySerial_;
        return true;
    }
    if (cmd.rfind("buy ", 0) == 0) {
        std::string n = arg(4);
        if (n == "flash") {
            n = "flashbang";
        } else if (n == "smoke" || n == "sgren") {
            n = "smokegrenade";
        }
        r = buyTimeLeft_ <= 0.f ? eco::Result::BuyTimeOver
                                : eco_.buyWeapon(arsenal_, team(), cs::idFromName(n.c_str()), true);
    } else if (cmd == "buyammo1" || cmd == "primammo") {
        r = buyTimeLeft_ <= 0.f ? eco::Result::BuyTimeOver
                                : eco_.buyAmmo(arsenal_, cs::Slot::Primary);
    } else if (cmd == "buyammo2" || cmd == "secammo") {
        r = buyTimeLeft_ <= 0.f ? eco::Result::BuyTimeOver
                                : eco_.buyAmmo(arsenal_, cs::Slot::Pistol);
    } else if (cmd == "vest" || cmd == "vesthelm" || cmd == "defuser" || cmd == "nvgs") {
        const eco::Item it = cmd == "vest"       ? eco::Item::Vest
                             : cmd == "vesthelm" ? eco::Item::VestHelm
                             : cmd == "defuser"  ? eco::Item::Defuser
                                                 : eco::Item::NVGs;
        r = buyTimeLeft_ <= 0.f ? eco::Result::BuyTimeOver : eco_.buyItem(it, team());
    } else if (cmd.rfind("money ", 0) == 0) {
        eco_.setMoney(std::atoi(arg(6).c_str()));
        return true;
    } else if (cmd.rfind("addmoney ", 0) == 0) {
        eco_.add(std::atoi(arg(9).c_str()));
        return true;
    } else if (cmd.rfind("killreward ", 0) == 0) {
        eco_.onKill(cs::idFromName(arg(11).c_str()));
        return true;
    } else if (cmd.rfind("endround ", 0) == 0) {
        const std::string w = arg(9);
        newRound();
        eco_.onRoundEnd(w != "loss", w == "bomb");
        return true;
    } else {
        return false;
    }
    lastBuy_ = r;
    ++buySerial_;
    if (r != eco::Result::Ok) {
        SDL_Log("buy '%s': %s", cmd.c_str(), eco::message(r));
    }
    return true;
}

Game::Loadout Game::snapshotLoadout() const {
    Loadout l;
    l.valid = true;
    l.primary = arsenal_.inSlot(cs::Slot::Primary);
    l.pistol = arsenal_.inSlot(cs::Slot::Pistol);
    auto nades = [&](cs::Id id) { return arsenal_.owns(id) ? arsenal_.count(id) : 0; };
    l.he = nades(cs::Id::HEGrenade);
    l.flash = nades(cs::Id::Flashbang);
    l.smoke = nades(cs::Id::Smoke);
    l.vest = eco_.armor() > 0;
    l.helm = eco_.helmet();
    l.defuser = eco_.defuser();
    l.nvgs = eco_.nvgs();
    return l;
}

eco::Result Game::buyLoadout(const Loadout& l) {
    int bought = 0;
    bool broke = false;
    auto note = [&](eco::Result r) {
        if (r == eco::Result::Ok) {
            ++bought;
        } else if (r == eco::Result::NoMoney) {
            broke = true;
        }
    };
    if (l.primary != cs::Id::None && arsenal_.inSlot(cs::Slot::Primary) == cs::Id::None) {
        note(eco_.buyWeapon(arsenal_, team(), l.primary, true));
    }
    if (l.pistol != cs::Id::None && !arsenal_.owns(l.pistol)) {
        note(eco_.buyWeapon(arsenal_, team(), l.pistol, true));
    }
    if (l.helm) {
        note(eco_.buyItem(eco::Item::VestHelm, team()));
    } else if (l.vest) {
        note(eco_.buyItem(eco::Item::Vest, team()));
    }

    const struct {
        cs::Id id;
        int want;
    } nades[3] = {
        {cs::Id::HEGrenade, l.he}, {cs::Id::Flashbang, l.flash}, {cs::Id::Smoke, l.smoke}};

    for (const auto& n : nades) {
        while (arsenal_.owns(n.id) ? arsenal_.count(n.id) < n.want : n.want > 0) {
            const eco::Result r = eco_.buyWeapon(arsenal_, team(), n.id);
            note(r);
            if (r != eco::Result::Ok) {
                break;
            }
        }
    }
    if (l.defuser) {
        note(eco_.buyItem(eco::Item::Defuser, team()));
    }
    if (l.nvgs) {
        note(eco_.buyItem(eco::Item::NVGs, team()));
    }
    return bought > 0 ? eco::Result::Ok : broke ? eco::Result::NoMoney : eco::Result::AlreadyOwned;
}

std::string Game::describeLoadout(const Loadout& l) {
    if (!l.valid) {
        return "nothing saved yet";
    }
    std::string s = l.primary != cs::Id::None ? cs::name(l.primary) : "no primary";
    if (l.pistol != cs::Id::None) {
        s += std::string(" + ") + cs::name(l.pistol);
    }
    if (l.helm) {
        s += ", vest + helmet";
    } else if (l.vest) {
        s += ", vest";
    }
    const int n = l.he + l.flash + l.smoke;
    if (n > 0) {
        s += ", " + std::to_string(n) + (n == 1 ? " grenade" : " grenades");
    }
    if (l.defuser) {
        s += ", defuser";
    }
    if (l.nvgs) {
        s += ", nvgs";
    }
    return s;
}

std::string Game::loadoutText() const {
    std::string t = std::string("autobuy=") + (autoBuy_ ? "1" : "0") + "\n";
    auto put = [&](const char* p, const Loadout& l) {
        if (!l.valid) {
            return;
        }
        const std::string k = p;
        t += k + "primary=" + (l.primary == cs::Id::None ? "none" : cs::name(l.primary)) + "\n" +
             k + "pistol=" + (l.pistol == cs::Id::None ? "none" : cs::name(l.pistol)) + "\n";
        t += k + "he=" + std::to_string(l.he) + "\n" + k + "flash=" + std::to_string(l.flash) +
             "\n" + k + "smoke=" + std::to_string(l.smoke) + "\n";
        t += k + "vest=" + (l.vest ? "1" : "0") + "\n" + k + "helm=" + (l.helm ? "1" : "0") + "\n" +
             k + "defuser=" + (l.defuser ? "1" : "0") + "\n" + k + "nvgs=" + (l.nvgs ? "1" : "0") +
             "\n";
    };
    put("fav.", favorite_);
    put("last.", lastLoadout_);
    return t;
}

void Game::setLoadoutText(const std::string& text) {
    Loadout fav, last;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) {
            e = text.size();
        }
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string k = line.substr(0, eq);
        const std::string v = line.substr(eq + 1);
        const int iv = std::atoi(v.c_str());
        if (k == "autobuy") {
            autoBuy_ = iv != 0;
            continue;
        }
        Loadout* l = k.rfind("fav.", 0) == 0 ? &fav : k.rfind("last.", 0) == 0 ? &last : nullptr;
        if (!l) {
            continue;
        }
        k = k.substr(k.find('.') + 1);
        l->valid = true;
        auto id = [&](const std::string& n) {
            return n == "none" ? cs::Id::None : cs::idFromName(n.c_str());
        };
        auto cnt = [&](int x) { return std::clamp(x, 0, 2); };
        if (k == "primary") {
            l->primary = id(v);
        } else if (k == "pistol") {
            l->pistol = id(v);
        } else if (k == "he") {
            l->he = cnt(iv);
        } else if (k == "flash") {
            l->flash = cnt(iv);
        } else if (k == "smoke") {
            l->smoke = cnt(iv);
        } else if (k == "vest") {
            l->vest = iv != 0;
        } else if (k == "helm") {
            l->helm = iv != 0;
        } else if (k == "defuser") {
            l->defuser = iv != 0;
        } else if (k == "nvgs") {
            l->nvgs = iv != 0;
        }
    }
    favorite_ = fav;
    lastLoadout_ = last;
    loadoutDirty_ = false;
}

void Game::doBotCommand(const std::string& cmd) {
    std::istringstream in(cmd);
    std::string verb, a, b;
    in >> verb >> a >> b;
    if (verb == "bot_add") {
        bool ct = !ct_;
        int skill = -1;
        for (const std::string& t : {a, b}) {
            if (t == "t") {
                ct = false;
            } else if (t == "ct") {
                ct = true;
            } else if (!t.empty()) {
                const int s = bot::parseSkill(t);
                if (s >= 0) {
                    skill = s;
                } else {
                    SDL_Log("bot_add: unknown argument '%s'", t.c_str());
                }
            }
        }
        if (bot::Bot* bt = addBot(ct, skill)) {
            SDL_Log("bot_add: %s joined the %s (skill %s)", bt->name.c_str(), ct ? "CT" : "T",
                    bot::skillName(bt->skill));
        }
    } else if (verb == "bot_kick") {
        std::string who;
        if (a.empty() ? bots_.kickLast(who) : bots_.kickByName(a, who)) {
            syncActors();
            SDL_Log("bot_kick: %s left", who.c_str());
        } else {
            SDL_Log("bot_kick: no such bot");
        }
    } else if (verb == "bot_kickall") {
        bots_.kickAll(true);
        syncActors();
        SDL_Log("bot_kickall");
    } else if (verb == "bot_skill") {
        const int s = bot::parseSkill(a);
        if (s < 0) {
            SDL_Log("bot_skill: use best|good|medium|worse|bad|expert|mixed or 1-6");
            return;
        }
        bot::Bot* one = b.empty() ? nullptr : bots_.byName(b);
        if (!b.empty() && !one) {
            SDL_Log("bot_skill: no bot named %s", b.c_str());
            return;
        }
        bots_.setSkill(s, one);
    } else {
        SDL_Log("unknown bot command: %s", cmd.c_str());
    }
}

int Game::aliveCount(bool ct) const {
    int n = (ct_ == ct && !dead_) ? 1 : 0;
    for (const auto& b : bots_.bots()) {
        n += b->ct == ct && b->alive;
    }
    return n;
}

int Game::aliveHealth(bool ct) const {
    int n = (ct_ == ct && !dead_) ? std::max(health_, 0) : 0;
    for (const auto& b : bots_.bots()) {
        if (b->ct == ct && b->alive) {
            n += std::max(b->health, 0);
        }
    }
    return n;
}

bool Game::newRoundNow() {
    if (!canNewRound()) {
        return false;
    }
    --round_;
    brass_.clear();
    puffs_.clear();
    clearNades();
    beginRound();
    return true;
}

std::vector<Game::Standing> Game::standings() const {
    std::vector<Standing> v;
    v.push_back({playerName_, kills_, deaths_, true, ct_, !dead_, false});
    for (const auto& b : bots_.bots()) {
        v.push_back({b->name, b->kills, b->deaths, false, b->ct, b->alive, !b->remote});
    }
    std::stable_sort(v.begin(), v.end(), [](const Standing& a, const Standing& b) {
        return a.kills != b.kills ? a.kills > b.kills : a.deaths < b.deaths;
    });
    return v;
}

Game::MatchSummary Game::matchSummary() const {
    MatchSummary s;
    s.wins[0] = wins_[0];
    s.wins[1] = wins_[1];
    s.winner = wins_[0] == wins_[1] ? -1 : (wins_[1] > wins_[0] ? 1 : 0);
    s.table = standings();
    for (int i = 0; i < int(s.table.size()); ++i) {
        if (s.mostKills < 0) {
            s.mostKills = i;
        }
        if (s.mvp < 0 && (s.winner < 0 || s.table[size_t(i)].ct == (s.winner == 1))) {
            s.mvp = i;
        }
    }
    return s;
}

void Game::startMatch(const gm::Config& cfgIn, bool ct, int botSkill) {
    cfg_ = cfgIn;
    cfg_.clamp();
    botSkill_ = botSkill;
    newGame(ct, 0, botSkill);
    eco_.setMoney(cfg_.startMoney);
    bots_.setStartMoney(cfg_.startMoney);
    bots_.setKnivesOnly(cfg_.botKnivesOnly);
    active_ = true;
    round_ = 0;
    wins_[0] = wins_[1] = 0;
    banner_.clear();
    const bool dm = gm::isFfa(cfg_.mode);
    vipId_ = -1;
    lmsAlivePrev_ = 0;
    bots_.setFreeForAll(dm);
    if (!noBots_) {
        ensureNav();
    }
    if (dm) {
        for (int i = 0; i < cfg_.dmPlayers - 1; ++i) {
            addBot(i % 2 == 0);
        }
        if (cfg_.mode == gm::Mode::Deathmatch) {
            phase_ = gm::Phase::Live;
            phaseT_ = cfg_.timeLimit;
            newRound();
            buyTimeLeft_ = eco::kBuyTime;
        } else {
            beginRound();
        }
    } else {
        for (int i = 0; i < cfg_.perTeam; ++i) {
            addBot(!ct);
        }
        for (int i = 0; i < cfg_.perTeam - 1; ++i) {
            addBot(ct);
        }
        if (cfg_.mode == gm::Mode::TeamDeathmatch) {
            phase_ = gm::Phase::Live;
            phaseT_ = cfg_.timeLimit;
            newRound();
            buyTimeLeft_ = eco::kBuyTime;
        } else {
            beginRound();
        }
    }
    if (joinWait_ > 0.f) {
        dead_ = true;
        health_ = 0;
    }
    ++matchSerial_;
    sentPhase_ = int(phase_);
    sentRound_ = round_;
    clockT_ = 0.f;
    netRounds_.clear();
    for (const auto& b : bots_.bots()) {
        b->kills = b->deaths = 0;
    }
    SDL_Log("match: %s, %d bots (%d v %d)", gm::name(cfg_.mode), bots_.count(),
            dm ? 1 : cfg_.perTeam, dm ? cfg_.dmPlayers - 1 : cfg_.perTeam);
}

void Game::beginRound() {
    const int prevVip = vipId_;
    vipId_ = -1;
    ++round_;
    drops_.clear();
    lastWinner_ = -1;
    swapSpawns_ = classic() && !bombMode() && ((round_ - 1) & 1) != 0;
    phase_ = gm::Phase::Freeze;
    phaseT_ = cfg_.freezeTime;
    banner_.clear();
    spawnIdx_[0] = spawnIdx_[1] = 0;
    bots_.setCombat(false);
    bots_.setWander(false);
    for (const auto& bp : bots_.bots()) {
        bot::Bot& b = *bp;
        if (b.remote) {
            continue;
        }
        syncActors();
        float o[3], yaw = 0;
        if (!findSpawn(b.ct, o, yaw, b.id)) {
            SDL_Log("round %d: no free spawn spot for %s", round_, b.name.c_str());
            continue;
        }
        const bool wasDead = !b.alive || b.id == prevVip;
        b.spawn(o, yaw);
        if (wasDead) {
            b.eco.onDeath();
            b.buyGear();
        }
    }
    syncActors();
    if ((dead_ && joinWait_ <= 0.f) || prevVip == kActorPlayer) {
        dead_ = false;
        arsenal_.reset();
        arsenal_.give(cs::Id::Knife);
        giveDefaultPistol();
        if (prevVip == kActorPlayer) {
            eco_.setArmor(0, false);
        }
    }
    health_ = 100;
    playerHitSlow_.reset();
    respawn(ct_);
    if (joinWait_ > 0.f) {
        dead_ = true;
        health_ = 0;
    }
    if (autoBuy_ && favorite_.valid) {
        buyLoadout(favorite_);
    }
    if (arsenal_.current() == cs::Id::Knife) {
        arsenal_.select(arsenal_.inSlot(cs::Slot::Pistol));
    }
    if (cfg_.mode == gm::Mode::Vip && netRole_ != 2) {
        pickVip();
    }
    if (cfg_.mode == gm::Mode::LastManStanding) {
        lmsAlivePrev_ = lmsAlive();
    }
    // A rich teammate bot buys a rifle for you when you are broke and have no primary weapon.
    if (classic() && round_ >= 2 && netRole_ == 0 && !dead_ && joinWait_ <= 0.f &&
        arsenal_.inSlot(cs::Slot::Primary) == cs::Id::None) {
        const cs::Id gift = ct_ ? cs::Id::M4A1 : cs::Id::AK47;
        const int price = cs::def(gift).price;
        bot::Bot* donor = nullptr;
        for (const auto& bp : bots_.bots()) {
            bot::Bot& b = *bp;
            if (b.alive && !b.remote && b.ct == ct_ && b.eco.money() >= price + 1000 &&
                (!donor || b.eco.money() > donor->eco.money())) {
                donor = &b;
            }
        }
        if (donor && eco_.money() < price) {
            donor->eco.add(-price);
            const float yr = player_.yaw * 0.0174533f;
            float pos[3] = {player_.origin[0] + std::cos(yr) * 40.f,
                            player_.origin[1] + std::sin(yr) * 40.f, player_.origin[2] + 20.f};
            const float vel[3] = {0.f, 0.f, 0.f};
            spawnDrop(gift, cs::def(gift).clip, cs::def(gift).reserveMax, pos, vel, player_.yaw,
                      0.5f);
            notices_.push_back(donor->name + " bought you a rifle.");
        }
    }
    resetBomb();
}

void Game::pickVip() {
    vipId_ = -1;
    std::vector<int> c;
    if (ct_ && !dead_) {
        c.push_back(kActorPlayer);
    }
    for (const auto& b : bots_.bots()) {
        if (b->ct && b->alive && !b->remote) {
            c.push_back(b->id);
        }
    }
    if (c.empty()) {
        return;
    }
    vipId_ = c[std::min(c.size() - 1, size_t(dropRnd() * float(c.size())))];
    if (vipId_ == kActorPlayer) {
        arsenal_.reset();
        arsenal_.give(cs::Id::Knife);
        giveDefaultPistol();
        arsenal_.select(arsenal_.inSlot(cs::Slot::Pistol));
        eco_.setArmor(100, true);
        health_ = 100;
    playerHitSlow_.reset();
    } else if (bot::Bot* v = bots_.byId(vipId_)) {
        v->makeVip();
    }
    for (const auto& bp : bots_.bots()) {
        bot::Bot& b = *bp;
        b.vipSelf = b.id == vipId_;
        b.vipGuard = b.ct;
        b.vipTarget = b.id == vipId_ ? -1 : vipId_;
    }
    SDL_Log("vip: %s", vipName().c_str());
}

std::string Game::vipName() const {
    if (vipId_ < 0) {
        return std::string();
    }
    if (vipId_ == kActorPlayer) {
        return playerName_;
    }
    const bot::Bot* b = bots_.byId(vipId_);
    return b ? b->name : std::string();
}

bool Game::actorAlive(int actorId) const {
    if (actorId == kActorPlayer) {
        return !dead_;
    }
    const bot::Bot* b = bots_.byId(actorId);
    return b && b->alive;
}

int Game::lmsAlive() const {
    int n = dead_ ? 0 : 1;
    for (const auto& b : bots_.bots()) {
        n += b->alive;
    }
    return n;
}

void Game::syncTeamScore() {
    wins_[0] = wins_[1] = 0;
    wins_[ct_ ? 1 : 0] += kills_;
    for (const auto& b : bots_.bots()) {
        wins_[b->ct ? 1 : 0] += b->kills;
    }
}

void Game::applyRoundEnd(int winner) {
    static const char* const teamName[2] = {"Terrorists", "Counter-Terrorists"};
    banner_ =
        winner >= 0 ? std::string(teamName[winner]) + " Win!" : std::string("Round Draw!");
    if (!dead_) {
        lastLoadout_ = snapshotLoadout();
        loadoutDirty_ = true;
    }
    eco_.onRoundEnd(winner == (ct_ ? 1 : 0), bombWin_);
    for (const auto& b : bots_.bots()) {
        b->eco.onRoundEnd(winner == (b->ct ? 1 : 0), bombWin_);
    }
}

void Game::finishRound(int winner) {
    static const char* const teamName[2] = {"Terrorists", "Counter-Terrorists"};
    lastWinner_ = winner;
    if (winner >= 0) {
        ++wins_[winner];
    }
    applyRoundEnd(winner);
    if ((winner >= 0 && wins_[winner] >= cfg_.winRounds) || round_ >= cfg_.maxRounds) {
        endMatch(wins_[0] == wins_[1]
                     ? std::string("Match draw")
                     : std::string(teamName[wins_[1] > wins_[0] ? 1 : 0]) + " win the match");
        return;
    }
    phase_ = gm::Phase::RoundEnd;
    phaseT_ = cfg_.endDelay;
    bots_.setCombat(false);
}

void Game::endMatch(const std::string& text) {
    banner_ = text;
    phase_ = gm::Phase::MatchEnd;
    phaseT_ = cfg_.matchEndDelay;
    bots_.setCombat(false);
    bots_.setWander(false);
    SDL_Log("match over: %s", text.c_str());
}

bool Game::pickDmSpawn(int skip, float o[3], float& yaw) {
    syncActors();
    bool have = false;
    float bestD = -1.f;
    for (int k = 0; k < 6; ++k) {
        float t[3], y = 0;
        if (!findSpawn((k & 1) != 0, t, y, skip)) {
            continue;
        }
        float d = 1e30f;
        auto near = [&](const float* p) {
            const float dx = p[0] - t[0], dy = p[1] - t[1], dz = p[2] - t[2];
            d = std::min(d, dx * dx + dy * dy + dz * dz);
        };
        if (skip != kActorPlayer && !dead_) {
            near(player_.origin);
        }
        for (const auto& b : bots_.bots()) {
            if (b->alive && b->id != skip) {
                near(b->origin);
            }
        }
        if (d > bestD) {
            bestD = d;
            o[0] = t[0];
            o[1] = t[1];
            o[2] = t[2];
            yaw = y;
            have = true;
        }
    }
    return have;
}

void Game::modeTick(float dt) {
    if (!active_) {
        return;
    }
    phaseT_ -= dt;
    if (netRole_ == 2) {
        if (phaseT_ < 0.f) {
            phaseT_ = 0.f;
        }
        if (gm::respawning(cfg_.mode)) {
            buyTimeLeft_ = eco::kBuyTime;
        }
        return;
    }
    if (cfg_.mode == gm::Mode::TeamDeathmatch) {
        if (phase_ == gm::Phase::MatchEnd) {
            if (phaseT_ <= 0.f) {
                startMatch(cfg_, ct_, botSkill_);
            }
            return;
        }
        buyTimeLeft_ = eco::kBuyTime;
        if (noBots_ && (members(false) == 0 || members(true) == 0)) {
            phaseT_ = cfg_.timeLimit;
            return;
        }
        syncTeamScore();
        static const char* const teamName[2] = {"Terrorists", "Counter-Terrorists"};
        if (wins_[0] >= cfg_.fragLimit || wins_[1] >= cfg_.fragLimit || phaseT_ <= 0.f) {
            endMatch(wins_[0] == wins_[1]
                         ? std::string("Match draw")
                         : std::string(teamName[wins_[1] > wins_[0] ? 1 : 0]) + " win the match");
        }
        return;
    }
    if (cfg_.mode == gm::Mode::Deathmatch) {
        if (phase_ == gm::Phase::MatchEnd) {
            if (phaseT_ <= 0.f) {
                startMatch(cfg_, ct_, botSkill_);
            }
            return;
        }
        buyTimeLeft_ = eco::kBuyTime;
        if (noBots_ && bots_.count() == 0) {
            phaseT_ = cfg_.timeLimit;
            return;
        }
        int best = kills_;
        std::string who = playerName_;
        for (const auto& b : bots_.bots()) {
            if (b->kills > best) {
                best = b->kills;
                who = b->name;
            }
        }
        if (best >= cfg_.fragLimit || phaseT_ <= 0.f) {
            endMatch(best <= 0 ? std::string("Nobody scored")
                               : (who == playerName_ ? std::string("You win the match")
                                                     : who + " wins the match"));
        }
        return;
    }
    switch (phase_) {
    case gm::Phase::Freeze:
        if (phaseT_ <= 0.f) {
            phase_ = gm::Phase::Live;
            phaseT_ = cfg_.roundTime;
            banner_.clear();
            bots_.setCombat(true);
            bots_.setWander(true);
        }
        break;
    case gm::Phase::Live: {
        if (cfg_.mode == gm::Mode::LastManStanding) {
            if (noBots_ && bots_.count() == 0) {
                phaseT_ = cfg_.roundTime;
                break;
            }
            if (netRole_ == 1 && cfg_.roundTime - phaseT_ < 1.2f) {
                break;
            }
            const int alive = lmsAlive();
            if (alive < lmsAlivePrev_) {
                const float cap = gm::kLmsBase + gm::kLmsPerAlive * float(alive);
                if (phaseT_ > cap) {
                    phaseT_ = cap;
                }
            }
            lmsAlivePrev_ = alive;
            if (alive <= 1 || phaseT_ <= 0.f) {
                std::string who;
                int bestHp = -1, bestKills = -1;
                auto consider = [&](const std::string& n, int hp, int k) {
                    if (hp > bestHp || (hp == bestHp && k > bestKills)) {
                        bestHp = hp;
                        bestKills = k;
                        who = n;
                    }
                };
                if (!dead_) {
                    consider(playerName_, std::max(health_, 0), kills_);
                }
                for (const auto& b : bots_.bots()) {
                    if (b->alive) {
                        consider(b->name, std::max(b->health, 0), b->kills);
                    }
                }
                if (who.empty()) {
                    lmsFinish("Nobody is left standing");
                } else {
                    lmsFinish(
                        who == playerName_
                            ? std::string(alive <= 1 ? "You are the last one standing"
                                                     : "You win on health")
                            : who + (alive <= 1 ? " is the last one standing" : " wins on health"));
                }
            }
            break;
        }
        if (noBots_ && (members(false) == 0 || members(true) == 0)) {
            phaseT_ = cfg_.roundTime;
            break;
        }
        if (netRole_ == 1 && cfg_.roundTime - phaseT_ < 1.2f) {
            break;
        }
        if (cfg_.mode == gm::Mode::Vip) {
            if (vipId_ < 0) {
                phaseT_ = cfg_.roundTime;
                break;
            }
            if (!actorAlive(vipId_)) {
                finishRound(0);
            } else if (aliveCount(false) == 0 || phaseT_ <= 0.f) {
                finishRound(1);
            }
            break;
        }
        const int t = aliveCount(false), c = aliveCount(true);
        if (bomb_.state == BombState::Planted) {
            // a planted bomb keeps the round going without any Terrorist left
            if (c == 0) {
                finishRound(0);
            }
        } else if (bombMode() && t > 0 && c > 0 && phaseT_ <= 0.f) {
            finishRound(1);
        } else if (t == 0 && c == 0) {
            finishRound(-1);
        } else if (t == 0) {
            finishRound(1);
        } else if (c == 0) {
            finishRound(0);
        } else if (phaseT_ <= 0.f) {
            const int ht = aliveHealth(false), hc = aliveHealth(true);
            finishRound(c > t ? 1 : t > c ? 0 : hc > ht ? 1 : ht > hc ? 0 : -1);
        }
        break;
    }
    case gm::Phase::RoundEnd:
        if (phaseT_ <= 0.f) {
            beginRound();
        }
        break;
    case gm::Phase::MatchEnd:
        if (phaseT_ <= 0.f) {
            startMatch(cfg_, ct_, botSkill_);
        }
        break;
    }
}

void Game::netRoundEmit(float dt) {
    if (netRole_ != 1 || !active_) {
        return;
    }
    clockT_ += dt;
    const bool changed = int(phase_) != sentPhase_ || round_ != sentRound_;
    if (!changed && clockT_ < 1.f) {
        return;
    }
    NetRound n;
    n.phase = int(phase_);
    n.winner = lastWinner_;
    n.clock = !changed;
    n.round = round_;
    n.wins[0] = wins_[0];
    n.wins[1] = wins_[1];
    n.phaseT = phaseT_ > 0.f ? phaseT_ : 0.f;
    n.banner = banner_;
    if (netRounds_.size() < 16) {
        netRounds_.push_back(n);
    }
    sentPhase_ = int(phase_);
    sentRound_ = round_;
    clockT_ = 0.f;
}

void Game::netRoundIn(const NetRound& n) {
    if (netRole_ != 2 || !active_ || n.phase < 0 || n.phase > int(gm::Phase::MatchEnd)) {
        return;
    }
    const gm::Phase ph = gm::Phase(n.phase);
    const gm::Phase before = phase_;
    if (roundBased()) {
        if (ph == gm::Phase::Freeze && (n.round != round_ || before != gm::Phase::Freeze)) {
            round_ = n.round - 1;
            beginRound();
        } else if (n.round != round_) {
            round_ = n.round;
            swapSpawns_ = ((round_ - 1) & 1) != 0;
            if (ph == gm::Phase::Live && !dead_) {
                dead_ = true;
                health_ = 0;
                diedAt_ = time_;
            }
        }
        if (before == gm::Phase::Live && (ph == gm::Phase::RoundEnd || ph == gm::Phase::MatchEnd) &&
            n.winner >= -1 && n.winner <= 1 && cfg_.mode != gm::Mode::LastManStanding) {
            applyRoundEnd(n.winner);
        }
    }
    wins_[0] = n.wins[0];
    wins_[1] = n.wins[1];
    phase_ = ph;
    if (!n.clock || std::fabs(phaseT_ - n.phaseT) > 0.4f) {
        phaseT_ = n.phaseT;
    }
    if (!n.clock || ph == gm::Phase::RoundEnd || ph == gm::Phase::MatchEnd) {
        banner_ = n.banner;
    }
    if (ph == gm::Phase::Live) {
        banner_.clear();
    }
}

void Game::switchTeam(bool ct) {
    if (ct == ct_) {
        return;
    }
    ct_ = ct;
    if (!active_) {
        respawn(ct);
        return;
    }
    if (freeForAll()) {
        if (!dead_) {
            dead_ = true;
            health_ = 0;
            diedAt_ = time_;
        }
        return;
    }
    if (!dead_) {
        dead_ = true;
        health_ = 0;
        diedAt_ = time_;
    }
}

void Game::netDropCreate(unsigned uid, cs::Id id, int clip, int reserve, const float pos[3],
                         const float vel[3], float yaw) {
    for (const WeaponDrop& d : drops_) {
        if (d.uid == uid) {
            return;
        }
    }
    suppressDropEv_ = true;
    spawnDrop(id, clip, reserve, pos, vel, yaw, 0.8f, false, uid);
    suppressDropEv_ = false;
}

void Game::netDropTaken(unsigned uid) {
    for (size_t i = 0; i < drops_.size(); ++i) {
        if (drops_[i].uid == uid) {
            drops_.erase(drops_.begin() + long(i));
            return;
        }
    }
}

void Game::spawnDrop(cs::Id id, int clip, int reserve, const float pos[3], const float vel[3],
                     float yaw, float pickupDelay, bool byPlayer, unsigned uid) {
    if (id == cs::Id::None || id == cs::Id::Knife) {
        return;
    }
    if (!uid && netOut_) {
        uid = (unsigned(netId_ + 1) << 20) | (++dropSeq_ & 0xFFFFFu);
    }
    if (netOut_ && !suppressDropEv_ && uid && netDrops_.size() < 64) {
        NetDrop e{false, uid, id, clip, reserve, {pos[0], pos[1], pos[2]}, {vel[0], vel[1], vel[2]},
                  yaw};
        netDrops_.push_back(e);
    }
    WeaponDrop d;
    d.uid = uid;
    d.id = id;
    d.clip = clip;
    d.reserve = reserve;
    d.yaw = yaw;
    d.born = time_;
    d.pickupAt = time_ + pickupDelay;
    d.byPlayer = byPlayer;
    for (int i = 0; i < 3; ++i) {
        d.pos[i] = pos[i];
        d.vel[i] = vel[i];
    }
    d.spin = (dropRnd() - 0.5f) * 540.f;
    drops_.push_back(d);
    while (int(drops_.size()) > drops::kMax) {
        drops_.erase(drops_.begin());
    }
}

void Game::dropOnDeath(const cs::Arsenal& a, const float origin[3], float yaw,
                       const float velocity[3], bool removeFromArsenal, cs::Arsenal* mut,
                       bool byPlayer) {
    cs::Id id = a.inSlot(cs::Slot::Primary);
    if (id == cs::Id::None) {
        id = a.inSlot(cs::Slot::Pistol);
    }
    if (id == cs::Id::None) {
        return;
    }
    cs::Arsenal::Slotted st{id, 0, 0};
    if (removeFromArsenal && mut) {
        mut->remove(id, &st);
    } else {
        st.clip = a.clip(id);
        st.reserve = a.count(id);
    }
    const float a0 = (dropRnd() * 360.f) * 0.0174533f, sp = 60.f + dropRnd() * 60.f;
    const float vel[3] = {velocity[0] * 0.5f + std::cos(a0) * sp,
                          velocity[1] * 0.5f + std::sin(a0) * sp, 120.f + dropRnd() * 60.f};
    spawnDrop(id, st.clip, st.reserve, origin, vel, yaw, 0.8f, byPlayer);
}

std::string Game::droppableName() const {
    if (dead_ || inputLocked()) {
        return std::string();
    }
    const cs::Id id = arsenal_.current();
    if (id == cs::Id::None || id == cs::Id::Knife) {
        return std::string();
    }
    return cs::name(id);
}

bool Game::dropWeapon() {
    if (droppableName().empty()) {
        return false;
    }
    cs::Arsenal::Slotted st;
    const cs::Id id = arsenal_.current();
    if (!arsenal_.remove(id, &st)) {
        return false;
    }
    const float yr = player_.yaw * 0.0174533f, pr = player_.pitch * 0.0174533f;
    const float fx = std::cos(yr) * std::cos(pr), fy = std::sin(yr) * std::cos(pr),
                fz = -std::sin(pr);
    float pos[3] = {player_.origin[0] + fx * 18.f, player_.origin[1] + fy * 18.f,
                    player_.origin[2] + pm_.viewHeight() - 6.f + fz * 18.f};
    float to[3] = {pos[0], pos[1], pos[2]}, from[3] = {player_.origin[0], player_.origin[1],
                                                       player_.origin[2] + pm_.viewHeight() - 6.f};
    const float mn[3] = {-drops::kHalfXY, -drops::kHalfXY, -drops::kHalfZ},
                mx[3] = {drops::kHalfXY, drops::kHalfXY, drops::kHalfZ};
    {
        const SweepResult r = sweepWorld(world_, from, to, mn, mx);
        if (!r.startsolid) {
            for (int i = 0; i < 3; ++i) {
                pos[i] = r.endpos[i];
            }
        } else {
            for (int i = 0; i < 3; ++i) {
                pos[i] = from[i];
            }
        }
    }
    const float vel[3] = {fx * 260.f + player_.velocity[0], fy * 260.f + player_.velocity[1],
                          fz * 260.f + 90.f + player_.velocity[2] * 0.5f};
    spawnDrop(id, st.clip, st.reserve, pos, vel, player_.yaw, 1.6f);
    if (!drops_.empty()) {
        drops_.back().noMagnet = true;
    }
    SDL_Log("dropped %s (%d/%d)", cs::name(id), st.clip, st.reserve);
    return true;
}

void Game::updateDrops(float dt) {
    const float mn[3] = {-drops::kHalfXY, -drops::kHalfXY, -drops::kHalfZ},
                mx[3] = {drops::kHalfXY, drops::kHalfXY, drops::kHalfZ};
    for (size_t i = 0; i < drops_.size();) {
        WeaponDrop& d = drops_[i];
        if (time_ - d.born > drops::kLife || d.pos[2] < -9000.f) {
            drops_.erase(drops_.begin() + long(i));
            continue;
        }
        ++i;
        if (d.resting) {
            continue;
        }
        d.vel[2] -= 800.f * dt;
        const float to[3] = {d.pos[0] + d.vel[0] * dt, d.pos[1] + d.vel[1] * dt,
                             d.pos[2] + d.vel[2] * dt};
        const SweepResult r = sweepWorld(world_, d.pos, to, mn, mx);
        d.yaw += d.spin * dt;
        if (r.startsolid) {
            d.vel[0] = d.vel[1] = d.vel[2] = 0.f;
            d.resting = true;
            d.spin = 0.f;
            continue;
        }
        for (int k = 0; k < 3; ++k) {
            d.pos[k] = r.endpos[k];
        }
        if (r.hit && r.fraction < 1.f) {
            const float vn =
                d.vel[0] * r.normal[0] + d.vel[1] * r.normal[1] + d.vel[2] * r.normal[2];
            for (int k = 0; k < 3; ++k) {
                d.vel[k] -= 1.35f * vn * r.normal[k];
            }
            if (r.normal[2] > 0.7f) {
                d.vel[0] *= 0.6f;
                d.vel[1] *= 0.6f;
                d.spin *= 0.5f;
                if (d.vel[0] * d.vel[0] + d.vel[1] * d.vel[1] + d.vel[2] * d.vel[2] < 40.f * 40.f) {
                    d.vel[0] = d.vel[1] = d.vel[2] = 0.f;
                    d.spin = 0.f;
                    d.resting = true;
                }
            }
        }
    }
}

bool Game::takeDrop(size_t index, bool swap) {
    if (index >= drops_.size()) {
        return false;
    }
    const WeaponDrop d = drops_[index];
    const cs::WeaponDef& wd = cs::def(d.id);
    auto announceTaken = [&] {
        if (netOut_ && d.uid && netDrops_.size() < 64) {
            NetDrop e{true, d.uid, d.id, 0, 0, {0, 0, 0}, {0, 0, 0}, 0};
            netDrops_.push_back(e);
        }
    };
    if (wd.slot == cs::Slot::Grenade) {
        if (arsenal_.owns(d.id)) {
            if (!arsenal_.addAmmo(d.id, d.reserve)) {
                return false;
            }
        } else {
            arsenal_.give(d.id);
            arsenal_.setAmmo(d.id, 0, d.reserve);
        }
        drops_.erase(drops_.begin() + long(index));
        announceTaken();
        return true;
    }
    const cs::Id held = arsenal_.inSlot(wd.slot);
    if (held != cs::Id::None && !swap) {
        return false;
    }
    drops_.erase(drops_.begin() + long(index));
    announceTaken();
    if (held != cs::Id::None) {
        cs::Arsenal::Slotted st;
        arsenal_.remove(held, &st);
        const float vel[3] = {0.f, 0.f, 40.f},
                    pos[3] = {player_.origin[0], player_.origin[1], player_.origin[2] - 30.f};
        spawnDrop(held, st.clip, st.reserve, pos, vel, player_.yaw, 1.0f);
        if (!drops_.empty()) {
            drops_.back().noMagnet = true;
        }
    }
    arsenal_.give(d.id);
    arsenal_.setAmmo(d.id, d.clip, d.reserve);
    SDL_Log("picked up %s (%d/%d)", cs::name(d.id), d.clip, d.reserve);
    return true;
}

bool Game::pickupWeapon(bool swap) {
    if (dead_ || inputLocked()) {
        return false;
    }
    size_t best = drops_.size();
    float bd = 1e9f;
    for (size_t i = 0; i < drops_.size(); ++i) {
        const WeaponDrop& d = drops_[i];
        if (time_ < d.pickupAt) {
            continue;
        }
        const float dx = d.pos[0] - player_.origin[0], dy = d.pos[1] - player_.origin[1],
                    dz = d.pos[2] - player_.origin[2];
        if (std::fabs(dz) > drops::kPickupZ) {
            continue;
        }
        const float dd = std::sqrt(dx * dx + dy * dy);
        if (dd < drops::kPickupRange && dd < bd) {
            bd = dd;
            best = i;
        }
    }
    return best < drops_.size() && takeDrop(best, swap);
}

void Game::pickupTick(bool use) {
    const bool useEdge = use && !useWas_;
    useWas_ = use;
    if (dead_ || drops_.empty()) {
        return;
    }
    if (useEdge && pickupWeapon(true)) {
        return;
    }
    const bool noPrimary = arsenal_.inSlot(cs::Slot::Primary) == cs::Id::None;
    for (size_t i = 0; i < drops_.size(); ++i) {
        const WeaponDrop& d = drops_[i];
        if (time_ < d.pickupAt) {
            continue;
        }
        const float dx = d.pos[0] - player_.origin[0], dy = d.pos[1] - player_.origin[1],
                    dz = d.pos[2] - player_.origin[2];

        float reach = drops::kPickupRange;
        if (noPrimary && !d.noMagnet && cs::def(d.id).slot == cs::Slot::Primary) {
            reach = d.byPlayer ? drops::kKillRange : drops::kAutoRange;
        }
        if (std::fabs(dz) > drops::kPickupZ || dx * dx + dy * dy > reach * reach) {
            continue;
        }
        if (takeDrop(i, false)) {
            return;
        }
    }
}

Game::LookedAt Game::lookedAt() const {
    if (dead_ || !map()) {
        return {};
    }
    const float d = 3.14159265f / 180.f, cp = std::cos(player_.pitch * d),
                sp = std::sin(player_.pitch * d);
    const cs::Vec3 a{player_.origin[0], player_.origin[1], player_.origin[2] + pm_.viewHeight()};
    const cs::Vec3 b{a.x + cp * std::cos(player_.yaw * d) * 8192.f,
                     a.y + cp * std::sin(player_.yaw * d) * 8192.f, a.z - sp * 8192.f};
    cs::TraceHit h;
    shooter_ = kActorPlayer;
    const bool got = traceRay(a, b, h);
    shooter_ = -1;
    if (!got || h.entity <= 0 || h.entity >= kTargetBase) {
        return {};
    }
    const bot::Bot* bt = bots_.byId(h.entity);
    if (!bt || !bt->alive) {
        return {};
    }
    return {bt->name, freeForAll() || bt->ct != ct_,
            bt->remote ? int(bt->net.health) : bt->health};
}
