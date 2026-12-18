// C4 for Classic rounds on maps that have bombsites: carry, drop, plant, explode, defuse, and the bots' part in it.
#include "game/game.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kPlantTime = 3.f, kFuse = 45.f, kDefuseTime = 10.f, kDefuseKitTime = 5.f;
constexpr float kUseRange = 64.f, kPickRange = 48.f, kBlastDamage = 500.f, kBlastRadius = 1750.f;
constexpr int kWorldAttacker = -2;

float dist2d(const float a[3], const float b[3]) { return std::hypot(a[0] - b[0], a[1] - b[1]); }
} // namespace

bool Game::bombMode() const {
    return classic() && netRole_ == 0 && hasMap_ && !map_.bombSites().empty();
}

int Game::bombSiteAt(const float p[3]) const {
    const auto& sites = map_.bombSites();
    for (size_t i = 0; i < sites.size(); ++i) {
        const auto& s = sites[i];
        if (p[0] >= s.mn[0] && p[0] <= s.mx[0] && p[1] >= s.mn[1] && p[1] <= s.mx[1] &&
            p[2] >= s.mn[2] - 40.f && p[2] <= s.mx[2] + 40.f) {
            return int(i);
        }
    }
    return -1;
}

bool Game::youCarryBomb() const {
    return bomb_.state == BombState::Carried && bomb_.carrier == kActorPlayer;
}

bool Game::canPlant() const {
    return bombMode() && phase_ == gm::Phase::Live && !dead_ && youCarryBomb() && player_.onGround &&
           bombSiteAt(player_.origin) >= 0;
}

bool Game::canDefuse() const {
    if (dead_ || !ct_ || bomb_.state != BombState::Planted || phase_ != gm::Phase::Live) {
        return false;
    }
    return player_.onGround && dist2d(player_.origin, bomb_.pos) < kUseRange &&
           std::fabs(player_.origin[2] - 36.f - bomb_.pos[2]) < 64.f;
}

float Game::bombProgress() const {
    return bomb_.need > 0.f ? std::min(1.f, bomb_.progress / bomb_.need) : 0.f;
}

std::vector<WeaponDrop> Game::bombBody() const {
    std::vector<WeaponDrop> v;
    if (bomb_.state == BombState::Dropped || bomb_.state == BombState::Planted ||
        bomb_.state == BombState::Defused) {
        WeaponDrop d;
        d.c4 = true;
        d.resting = true;
        for (int k = 0; k < 3; ++k) {
            d.pos[k] = bomb_.pos[k];
        }
        d.pos[2] += drops::kHalfZ;
        v.push_back(d);
    }
    return v;
}

void Game::resetBomb() {
    bomb_ = Bomb();
    bombWin_ = false;
    for (const auto& b : bots_.bots()) {
        b->hasOrder = false;
    }
    if (!bombMode()) {
        return;
    }
    std::vector<int> ts;
    if (!ct_ && !dead_) {
        ts.push_back(kActorPlayer);
    }
    for (const auto& b : bots_.bots()) {
        if (!b->ct && b->alive) {
            ts.push_back(b->id);
        }
    }
    if (ts.empty()) {
        return;
    }
    bomb_.state = BombState::Carried;
    bomb_.carrier = ts[std::min(ts.size() - 1, size_t(dropRnd() * float(ts.size())))];
    bomb_.target = int(std::min(map_.bombSites().size() - 1,
                                size_t(dropRnd() * float(map_.bombSites().size()))));
    if (bomb_.carrier == kActorPlayer) {
        notices_.push_back("You have the bomb!");
    }
}

// The floor point under an actor's origin (hull centre).
void Game::setBombPos(const float origin[3]) {
    const float a[3] = {origin[0], origin[1], origin[2]}, z[3] = {a[0], a[1], a[2] - 512.f};
    const float mn[3] = {-2, -2, 0}, mx[3] = {2, 2, 1};
    const SweepResult dn = sweepWorld(world_, a, z, mn, mx);
    bomb_.pos[0] = origin[0];
    bomb_.pos[1] = origin[1];
    bomb_.pos[2] = dn.hit && !dn.startsolid ? dn.endpos[2] : origin[2] - 36.f;
}

void Game::plantBomb(int actor, const float origin[3]) {
    setBombPos(origin);
    bomb_.state = BombState::Planted;
    bomb_.carrier = -1;
    bomb_.actor = -1;
    bomb_.progress = 0.f;
    bomb_.timer = kFuse;
    bomb_.beepT = 0.f;
    if (actor == kActorPlayer) {
        eco_.onBombPlant();
    } else if (bot::Bot* b = bots_.byId(actor)) {
        b->eco.onBombPlant();
    }
    notices_.push_back("The bomb has been planted.");
    queueWorldSound("weapons/c4_plant.wav", bomb_.pos, 1.f, 0.3f, 1.f, false);
    emitNoise(bomb_.pos, 900.f, actor);
}

void Game::explodeBomb() {
    bomb_.state = BombState::Exploded;
    queueWorldSound("weapons/c4_explode1.wav", bomb_.pos, 1.f, 0.f, 1.f, true);
    emitNoise(bomb_.pos, 4000.f, -1);
    auto falloff = [&](const float p[3]) {
        const float d = std::hypot(dist2d(p, bomb_.pos), p[2] - bomb_.pos[2]);
        return kBlastDamage * (1.f - d / kBlastRadius);
    };
    const bool decided = phase_ != gm::Phase::Live;
    if (!dead_ && falloff(player_.origin) > 0.f) {
        damage(kWorldAttacker, kActorPlayer, falloff(player_.origin), 0, cs::Id::HEGrenade);
    }
    for (const auto& b : bots_.bots()) {
        if (b->alive && falloff(b->origin) > 0.f) {
            damage(kWorldAttacker, b->id, falloff(b->origin), 0, cs::Id::HEGrenade);
        }
    }
    for (int i = 0; i < 6; ++i) {
        const float at[3] = {bomb_.pos[0] + (dropRnd() - .5f) * 120.f,
                             bomb_.pos[1] + (dropRnd() - .5f) * 120.f, bomb_.pos[2] + 30.f};
        const float vel[3] = {0, 0, 40.f};
        nadePuff(at, vel, 5.f, 1.2f, false, 1);
    }
    if (!decided) {
        bombWin_ = true;
        finishRound(0);
        if (phase_ == gm::Phase::RoundEnd) {
            banner_ = "Target Successfully Bombed!";
        }
    }
}

void Game::bombTick(float dt, bool use) {
    if (!bombMode() || bomb_.state == BombState::None) {
        return;
    }
    const bool live = phase_ == gm::Phase::Live;

    if (bomb_.state == BombState::Carried) {
        const bot::Bot* c = bomb_.carrier == kActorPlayer ? nullptr : bots_.byId(bomb_.carrier);
        if (bomb_.carrier == kActorPlayer ? dead_ : (!c || !c->alive)) {
            setBombPos(bomb_.carrier == kActorPlayer ? player_.origin
                                                     : (c ? c->origin : player_.origin));
            bomb_.state = BombState::Dropped;
            bomb_.carrier = -1;
            bomb_.actor = -1;
            bomb_.progress = 0.f;
        }
    }

    if (bomb_.state == BombState::Dropped) {
        auto reaches = [&](const float o[3]) {
            return dist2d(o, bomb_.pos) < kPickRange && std::fabs(o[2] - 36.f - bomb_.pos[2]) < 64.f;
        };
        if (!ct_ && !dead_ && reaches(player_.origin)) {
            bomb_.state = BombState::Carried;
            bomb_.carrier = kActorPlayer;
            notices_.push_back("You have picked up the bomb!");
        } else {
            for (const auto& b : bots_.bots()) {
                if (!b->ct && b->alive && reaches(b->origin)) {
                    bomb_.state = BombState::Carried;
                    bomb_.carrier = b->id;
                    break;
                }
            }
        }
    }

    // Who is working on the bomb this tick: you while holding use, otherwise a bot that is in place and still.
    int actor = -1;
    float need = 0.f;
    if (live && bomb_.state == BombState::Carried) {
        if (bomb_.carrier == kActorPlayer) {
            if (use && canPlant()) {
                actor = kActorPlayer;
            }
        } else if (bot::Bot* b = bots_.byId(bomb_.carrier)) {
            if (b->alive && b->onGround && !b->firedRecently(time_) && bombSiteAt(b->origin) >= 0) {
                actor = b->id;
            }
        }
        need = kPlantTime;
    } else if (live && bomb_.state == BombState::Planted) {
        if (use && canDefuse()) {
            actor = kActorPlayer;
            need = eco_.defuser() ? kDefuseKitTime : kDefuseTime;
        } else {
            for (const auto& b : bots_.bots()) {
                if (b->ct && b->alive && b->onGround && !b->firedRecently(time_) &&
                    dist2d(b->origin, bomb_.pos) < kUseRange &&
                    std::fabs(b->origin[2] - 36.f - bomb_.pos[2]) < 64.f) {
                    actor = b->id;
                    need = b->eco.defuser() ? kDefuseKitTime : kDefuseTime;
                    break;
                }
            }
        }
    }
    if (actor != bomb_.actor) {
        bomb_.actor = actor;
        bomb_.progress = 0.f;
        if (actor >= 0 && bomb_.state == BombState::Planted) {
            queueWorldSound("weapons/c4_disarm.wav", bomb_.pos, 1.f, 0.8f, 1.f, false);
        } else if (actor >= 0) {
            const bot::Bot* b = actor == kActorPlayer ? nullptr : bots_.byId(actor);
            queueWorldSound("weapons/c4_click.wav", b ? b->origin : player_.origin, 1.f, 0.8f, 1.f,
                            actor == kActorPlayer);
        }
    }
    bomb_.need = actor >= 0 ? need : 0.f;
    if (actor >= 0) {
        bomb_.progress += dt;
        if (bot::Bot* b = actor == kActorPlayer ? nullptr : bots_.byId(actor)) {
            b->weapon = "c4";
        }
        if (bomb_.progress >= need) {
            if (bomb_.state == BombState::Carried) {
                const bot::Bot* b = actor == kActorPlayer ? nullptr : bots_.byId(actor);
                plantBomb(actor, b ? b->origin : player_.origin);
            } else {
                bomb_.state = BombState::Defused;
                bomb_.actor = -1;
                bomb_.need = 0.f;
                queueWorldSound("weapons/c4_disarmed.wav", bomb_.pos, 1.f, 0.3f, 1.f, false);
                finishRound(1);
                if (phase_ == gm::Phase::RoundEnd) {
                    banner_ = "The bomb has been defused!";
                }
            }
        }
    }

    if (bomb_.state == BombState::Planted) {
        bomb_.timer -= dt;
        bomb_.beepT -= dt;
        if (bomb_.timer <= 0.f) {
            explodeBomb();
        } else {
            if (bomb_.beepT <= 0.f) {
                const float f = bomb_.timer / kFuse;
                const int stage = std::clamp(5 - int(f * 5.f), 1, 5);
                queueWorldSound("weapons/c4_beep" + std::to_string(stage) + ".wav", bomb_.pos, 1.f,
                                0.5f, 1.f, false);
                bomb_.beepT = 0.15f + 0.85f * f;
            }
            if (phase_ == gm::Phase::Live) {
                phaseT_ = bomb_.timer;
            }
        }
    }
    bombOrders();
}

void Game::bombOrders() {
    const auto& sites = map_.bombSites();
    auto centre = [&](int i, float out[3]) {
        const auto& s = sites[size_t(i)];
        out[0] = (s.mn[0] + s.mx[0]) * 0.5f;
        out[1] = (s.mn[1] + s.mx[1]) * 0.5f;
        out[2] = 80.f;
        // the box is taller than the floor: stand on the nav node nearest its middle
        const int n = nav_.ready() ? nav_.nearest(out, 800.f) : -1;
        if (n >= 0) {
            for (int k = 0; k < 3; ++k) {
                out[k] = nav_.node(n).p[k];
            }
        } else {
            out[2] = s.mn[2] + 36.f;
        }
    };
    auto send = [](bot::Bot& b, const float p[3], float radius) {
        b.hasOrder = true;
        for (int k = 0; k < 3; ++k) {
            b.orderPos[k] = p[k];
        }
        b.orderRadius = radius;
    };
    const float above[3] = {bomb_.pos[0], bomb_.pos[1], bomb_.pos[2] + 36.f};
    int nearT = -1, nearCT = -1;
    float dT = 1e9f, dCT = 1e9f;
    for (const auto& b : bots_.bots()) {
        const float d = dist2d(b->origin, bomb_.pos);
        if (b->alive && !b->ct && d < dT) {
            dT = d;
            nearT = b->id;
        }
        if (b->alive && b->ct && d < dCT) {
            dCT = d;
            nearCT = b->id;
        }
    }
    for (const auto& bp : bots_.bots()) {
        bot::Bot& b = *bp;
        b.hasOrder = false;
        if (!b.alive || phase_ != gm::Phase::Live) {
            continue;
        }
        float c[3];
        if (bomb_.state == BombState::Planted) {
            if (!b.ct) {
                send(b, above, 300.f);
            } else {
                // only one goes right up to it: a crowd would jam the ramps
                send(b, above, b.id == nearCT ? 40.f : 650.f);
            }
        } else if (bomb_.state == BombState::Dropped && b.id == nearT) {
            send(b, above, 16.f);
        } else if (bomb_.state == BombState::Carried && !b.ct) {
            centre(bomb_.target, c);
            if (b.id == bomb_.carrier) {
                // Walk to the middle of the site, then stand still and plant.
                send(b, c, bombSiteAt(b.origin) >= 0 ? 4000.f : 48.f);
            } else if (b.id % 2) {
                send(b, c, 300.f);
            }
        }
    }
}
