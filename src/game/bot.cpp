#include "game/bot.h"
#include "game/grenades.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include "game/economy.h"

namespace bot {

namespace {
Skill g_skills[kNumSkills];
bool g_ready = false;

void row(Skill& s, float xs0, float xs1, float ys0, float ys1, float xo0, float xo1, float yo0,
         float yo1, float a0, float a1, float se0, float se1, float detect, bool predict, int hear,
         int fov, bool circle, bool items) {
    s.minXAimSpeed = xs0;
    s.maxXAimSpeed = xs1;
    s.minYAimSpeed = ys0;
    s.maxYAimSpeed = ys1;
    s.minXAimOffset = xo0;
    s.maxXAimOffset = xo1;
    s.minYAimOffset = yo0;
    s.maxYAimOffset = yo1;
    s.minAttackDelay = a0;
    s.maxAttackDelay = a1;
    s.minSearchDelay = se0;
    s.maxSearchDelay = se1;
    s.alwaysDetectDistance = detect;
    s.canPredict = predict;
    s.maxHearVolume = hear;
    s.fov = float(fov);
    s.canCircleStrafe = circle;
    s.canSearchItemsInCombat = items;
}

void order(float& a, float& b) {
    if (a > b) {
        std::swap(a, b);
    }
}

namespace nerf {
constexpr float kReaction = 1.0f;
constexpr float kSearch = 1.0f;
constexpr float kDetect = 1.0f;
constexpr float kFov = 1.0f;
constexpr float kHear = 1.0f;
constexpr float kAimSpeed = 1.0f;
constexpr float kAimError = 1.0f;
constexpr float kHeadshot = 1.0f;
constexpr float kRecoil = 1.0f;
} // namespace nerf

void initSkills() {

    row(g_skills[0], 330, 355, 400, 450, 15, 20, 10, 15, 0.10f, 0.4f, 0.09f, 0.12f, 12.0f, true, 75,
        200, true, true);
    row(g_skills[1], 250, 265, 260, 285, 20, 25, 15, 20, 0.30f, 0.6f, 0.12f, 0.17f, 10.0f, true, 60,
        160, true, true);
    row(g_skills[2], 190, 125, 210, 240, 25, 30, 20, 25, 0.75f, 1.0f, 0.18f, 0.22f, 8.0f, false, 45,
        130, true, false);
    row(g_skills[3], 155, 170, 160, 210, 30, 35, 25, 30, 1.20f, 1.6f, 0.25f, 0.30f, 6.0f, false, 30,
        120, false, false);
    row(g_skills[4], 45, 60, 125, 180, 35, 40, 30, 35, 1.50f, 2.0f, 0.30f, 0.36f, 4.0f, false, 15,
        110, false, false);
    row(g_skills[5], 420, 450, 500, 560, 8, 12, 5, 9, 0.05f, 0.2f, 0.06f, 0.09f, 14.0f, true, 90,
        220, true, true);
    for (Skill& s : g_skills) {
        order(s.minXAimSpeed, s.maxXAimSpeed);
        order(s.minYAimSpeed, s.maxYAimSpeed);
        order(s.minXAimOffset, s.maxXAimOffset);
        order(s.minYAimOffset, s.maxYAimOffset);
        order(s.minAttackDelay, s.maxAttackDelay);
        order(s.minSearchDelay, s.maxSearchDelay);
        s.minAttackDelay *= nerf::kReaction;
        s.maxAttackDelay *= nerf::kReaction;
        s.minSearchDelay *= nerf::kSearch;
        s.maxSearchDelay *= nerf::kSearch;
        s.alwaysDetectDistance *= nerf::kDetect;
        s.fov *= nerf::kFov;
        s.maxHearVolume = int(s.maxHearVolume * nerf::kHear);
        s.minXAimSpeed *= nerf::kAimSpeed;
        s.maxXAimSpeed *= nerf::kAimSpeed;
        s.minYAimSpeed *= nerf::kAimSpeed;
        s.maxYAimSpeed *= nerf::kAimSpeed;
    }
    g_ready = true;
}

const char* const kSkillNames[kNumSkills] = {"best", "good", "medium", "worse", "bad", "expert"};

struct AimStyle {
    float errDeg;
    float headChance;
    float recoilComp;
};

const AimStyle kAim[kNumSkills] = {{4.5f, 0.12f, 0.30f},  {6.0f, 0.09f, 0.22f},
                                   {8.0f, 0.06f, 0.15f},  {10.0f, 0.03f, 0.08f},
                                   {13.0f, 0.01f, 0.03f}, {3.0f, 0.18f, 0.40f}};
constexpr float kAimTime = 0.22f, kAimMaxSpeed = 360.f;
constexpr float kMoveTurnRate = 600.f, kStrafeRate = 7.f;

// Critically damped follow: speeds up and slows down gradually and does not overshoot.
inline float smoothDamp(float offset, float& vel, float time, float dt) {
    const float w = 2.f / time, x = w * dt;
    const float e = 1.f / (1.f + x + 0.48f * x * x + 0.235f * x * x * x);
    const float t = (vel + w * offset) * dt;
    vel = (vel - w * t) * e;
    return (offset + t) * e;
}

inline float wrap180(float a) {
    while (a > 180.f) {
        a -= 360.f;
    }
    while (a < -180.f) {
        a += 360.f;
    }
    return a;
}

inline float rand01(uint32_t r) {
    return float(r & 0xFFFF) / 65535.f;
}

const char* const kNames[] = {"Rusty",   "Viper",   "Nomad",  "Ghost",  "Hunter",   "Bishop",
                              "Cobra",   "Dagger",  "Echo",   "Falcon", "Griffin",  "Hawk",
                              "Iceman",  "Jester",  "Kilo",   "Lynx",   "Maverick", "Nitro",
                              "Omen",    "Paladin", "Quill",  "Raven",  "Saber",    "Tango",
                              "Ulysses", "Vector",  "Wraith", "Xenon",  "Yankee",   "Zulu"};
} // namespace

const Skill& skill(int nr) {
    if (!g_ready) {
        initSkills();
    }
    return g_skills[std::clamp(nr, 0, kNumSkills - 1)];
}

const char* skillName(int nr) {
    return nr == kSkillMixed ? "mixed" : kSkillNames[std::clamp(nr, 0, kNumSkills - 1)];
}

int parseSkill(const std::string& s) {
    std::string l;
    for (char c : s) {
        l += char(std::tolower((unsigned char)c));
    }
    for (int i = 0; i < kNumSkills; ++i) {
        if (l == kSkillNames[i]) {
            return i;
        }
    }
    if (l == "mixed" || l == "random") {
        return kSkillMixed;
    }
    if (l.size() == 1 && l[0] >= '1' && l[0] <= '6') {
        return l[0] - '1';
    }
    return -1;
}

Bot::Bot() = default;
Bot::~Bot() = default;

void Bot::init(PmWorld* world, int id_, bool ct_, int skill_, const std::string& name_, int model_,
               const std::string& weapon_) {
    id = id_;
    ct = ct_;
    skill = std::clamp(skill_, 0, kNumSkills - 1);
    name = name_;
    model = model_;
    weapon = weapon_;
    world_ = world;
    pm_.reset(new PmGlue);
    const float z[3] = {0, 0, 0};
    pm_->init(world, z);
    pm_->setActorId(id);
    rng_ = 0x9E3779B9u * unsigned(id_ + 1);
    if (!rng_) {
        rng_ = 1;
    }
    camper_ = (rnd() % 100u) < 30u;
    arsenal.setSeed(0xA11CE000u + unsigned(id_) * 7919u);
}

void Bot::spawn(const float o[3], float y) {
    hitSlow.reset();
    pm_->setOrigin(o[0], o[1], o[2]);
    for (int i = 0; i < 3; ++i) {
        origin[i] = o[i];
        prevOrigin[i] = o[i];
        velocity[i] = 0;
    }
    yaw = y;
    prevYaw = y;
    pitch = 0;
    prevPitch = 0;
    moveYaw_ = y;
    moving_ = false;
    strafe_ = 0;
    alive = true;
    onGround = false;
    ducking = false;
    sleeping_ = false;
    health = 100;
    enemyId = -1;
    histEnemy_ = -1;
    histN_ = 0;
    lookYawVel_ = lookPitchVel_ = 0.f;
    aimRollAt_ = aimOffAt_ = 0;
    for (int k = 0; k < 3; ++k) {
        aimOff_[k] = aimOffGoal_[k] = aimOffVel_[k] = 0.f;
    }
    holdUntil_ = 0;
    ambush_ = false;
    spawnT_ = -1;
    spotGoal_ = false;
    rusher_ = (rnd() % 100u) < 35u;
    hearAt_ = 0;
    wantNade = cs::Id::None;
    hasLoot = false;
    path_.clear();
    chasing_ = false;
    lastSeenT_ = -100;
    ev_.clear();
}

void Bot::giveLoadout(cs::Id primary) {
    arsenal.reset();
    arsenal.give(cs::Id::Knife);
    if (knivesOnly) {
        arsenal.select(cs::Id::Knife);
        weapon = cs::name(arsenal.current());
        return;
    }
    arsenal.give(ct ? cs::Id::USP : cs::Id::Glock18);
    if (primary != cs::Id::None) {
        arsenal.give(primary);
        arsenal.select(primary);
    } else {
        arsenal.select(ct ? cs::Id::USP : cs::Id::Glock18);
    }
    weapon = cs::name(arsenal.current());
}

void Bot::makeVip() {
    giveLoadout(cs::Id::None);
    eco.setArmor(100, true);
    heNades = flashNades = smokeNades = 0;
    health = 100;
}

void Bot::buyNades() {
    heNades = flashNades = smokeNades = 0;
    if (knivesOnly) {
        return;
    }
    if (arsenal.inSlot(cs::Slot::Primary) == cs::Id::None) {
        return;
    }
    if (rnd() % 100u < 35u && eco.money() >= cs::def(cs::Id::HEGrenade).price) {
        eco.add(-cs::def(cs::Id::HEGrenade).price);
        heNades = 1;
    }
    if (rnd() % 100u < 35u && eco.money() >= cs::def(cs::Id::Flashbang).price) {
        eco.add(-cs::def(cs::Id::Flashbang).price);
        flashNades = 1;
    }
    if (rnd() % 100u < 20u && eco.money() >= cs::def(cs::Id::Smoke).price) {
        eco.add(-cs::def(cs::Id::Smoke).price);
        smokeNades = 1;
    }
}

void Bot::buyGear() {
    arsenal.reset();
    arsenal.give(cs::Id::Knife);
    if (knivesOnly) {
        arsenal.select(cs::Id::Knife);
        weapon = cs::name(arsenal.current());
        return;
    }
    arsenal.give(ct ? cs::Id::USP : cs::Id::Glock18);
    const eco::Team team = ct ? eco::Team::CT : eco::Team::T;
    const int money = eco.money();
    const bool pro = skill <= 1 || skill == 5;
    // Eco round: with not quite enough for a rifle, half of the bots save and play the pistol so the
    // next round's loss bonus can buy a full set.
    const bool save = money >= 1500 && money < 2700 && rnd() % 100u < 45u;
    std::vector<cs::Id> prefs;
    if (money >= 5400 && pro && rnd() % 4u == 0) {
        prefs.push_back(cs::Id::AWP);
    }
    if (money >= 3500 && rnd() % 3u == 0) {
        prefs.push_back(ct ? cs::Id::AUG : cs::Id::SG552);
    }
    if (save) {
        // nothing: keep the money
    } else if (money >= 2000) {
        if (ct) {
            prefs.push_back(cs::Id::M4A1);
            prefs.push_back(cs::Id::Famas);
            prefs.push_back(cs::Id::M3);
            prefs.push_back(cs::Id::MP5N);
        } else {
            prefs.push_back(cs::Id::AK47);
            prefs.push_back(cs::Id::Galil);
            prefs.push_back(cs::Id::M3);
            prefs.push_back(cs::Id::MP5N);
        }
    } else if (money >= 1500) {
        prefs.push_back(cs::Id::MP5N);
        prefs.push_back(ct ? cs::Id::TMP : cs::Id::MAC10);
    }
    for (cs::Id id : prefs) {
        if (eco.buyWeapon(arsenal, team, id) == eco::Result::Ok) {
            break;
        }
    }
    if (!save && arsenal.inSlot(cs::Slot::Primary) == cs::Id::None && money >= 1300 && money < 2000) {
        eco.buyWeapon(arsenal, team,
                      (pro || rnd() % 2u) ? cs::Id::Deagle
                                          : (ct ? cs::Id::FiveSeven : cs::Id::P228));
    }
    if (save) {
        // saving: no armor either
    } else if (eco.money() >= eco::itemPrice(eco::Item::VestHelm, false)) {
        eco.buyItem(eco::Item::VestHelm, team);
    } else if (eco.money() >= eco::itemPrice(eco::Item::Vest, false)) {
        eco.buyItem(eco::Item::Vest, team);
    }
    if (ct && !save && eco.money() >= eco::itemPrice(eco::Item::Defuser, false)) {
        eco.buyItem(eco::Item::Defuser, team); // CT bots defuse in half the time with a kit
    }
    const cs::Id prim = arsenal.inSlot(cs::Slot::Primary), pist = arsenal.inSlot(cs::Slot::Pistol);
    arsenal.select(prim != cs::Id::None
                       ? prim
                       : (pist != cs::Id::None ? pist : (ct ? cs::Id::USP : cs::Id::Glock18)));
    weapon = cs::name(arsenal.current());
    buyNades();
}

void Bot::respawn(const float o[3], float y) {
    eco.onDeath();
    eco.add(eco::kLossBase);
    spawn(o, y);
    buyGear();
}

void Bot::say(double now, const char* text, double cooldown) {
    if (remote || now - radioAt_ < cooldown) {
        return;
    }
    radioAt_ = now;
    radio_.push_back(text);
    if (radio_.size() > 4) {
        radio_.erase(radio_.begin());
    }
}

bool Bot::takeDamage(float dmg, int, double now) {
    if (!alive) {
        return false;
    }
    const int before = health;
    health -= int(std::ceil(dmg));
    if (health > 0 && before >= 50 && health < 50) {
        say(now, "Taking fire... need assistance!", 3.0);
    }
    if (health > 0) {
        return false;
    }
    health = 0;
    alive = false;
    ++deaths;
    diedAt = now;
    enemyId = -1;
    path_.clear();
    for (int k = 0; k < 3; ++k) {
        velocity[k] = 0;
    }
    ev_.clear();
    return true;
}

void Bot::eyePos(float e[3]) const {
    e[0] = origin[0];
    e[1] = origin[1];
    e[2] = origin[2] + (ducking ? 12.f : 17.f);
}

bool Bot::inFov(const float p[3]) const {
    const float dx = p[0] - origin[0], dy = p[1] - origin[1], len = std::hypot(dx, dy);
    if (len < 1e-3f) {
        return true;
    }
    const float c = std::clamp(
        (dx * std::cos(yaw * 0.01745329f) + dy * std::sin(yaw * 0.01745329f)) / len, -1.f, 1.f);
    return bot::skill(skill).fov * 0.5f >= std::acos(c) * 57.29578f;
}

bool Bot::visible(const float eye[3], const float to[3]) const {
    const float z[3] = {0, 0, 0};
    const SweepResult r = sweepWorld(*world_, eye, to, z, z);
    if (r.startsolid || r.hit) {
        return false;
    }
    return !(smoke && smoke->blocks(eye, to));
}

const Contact* Bot::findEnemy(double now, const std::vector<Contact>& others) {
    const Skill& sk = bot::skill(skill);
    if (now < blindUntil) {
        enemyId = -1;
        return nullptr;
    }
    float eye[3];
    eyePos(eye);
    auto seen = [&](const Contact& c) {
        const float t[3] = {c.pos[0], c.pos[1], contactEyeZ(c)};
        return visible(eye, t);
    };
    if (enemyId >= 0) {
        for (const Contact& c : others) {
            if (c.id == enemyId) {
                if (hostile(c) && seen(c)) {
                    return &c;
                }
                break;
            }
        }
        enemyId = -1;
    }
    if (now < searchAt_) {
        return nullptr;
    }
    searchAt_ = now + sk.minSearchDelay +
                (sk.maxSearchDelay - sk.minSearchDelay) * float(rnd() & 0xFFFF) / 65535.f;
    const Contact* best = nullptr;
    float bd = 1e30f;
    for (const Contact& c : others) {
        if (!hostile(c)) {
            continue;
        }
        const float t[3] = {c.pos[0], c.pos[1], contactEyeZ(c)};
        const float d =
            std::sqrt((t[0] - eye[0]) * (t[0] - eye[0]) + (t[1] - eye[1]) * (t[1] - eye[1]) +
                      (t[2] - eye[2]) * (t[2] - eye[2]));
        if (d >= bd) {
            continue;
        }
        if (!(inFov(t) || d < sk.alwaysDetectDistance * 16.f)) {
            continue;
        }
        if (!visible(eye, t)) {
            continue;
        }
        bd = d;
        best = &c;
    }
    if (best) {
        if (enemyId != best->id) {
            aimRollAt_ = 0;
        }
        enemyId = best->id;
        shootAt_ = now + 0.25 + sk.minAttackDelay +
                   (sk.maxAttackDelay - sk.minAttackDelay) * float(rnd() & 0xFFFF) / 65535.f;
    }
    return best;
}

void Bot::manageWeapon(double now, bool enemyVisible, UserCmd& c) {
    if (now < weaponCheckAt_) {
        if (!enemyVisible && arsenal.clip() < arsenal.reserve() && arsenal.clip() == 0) {
            c.reload = true;
        }
        return;
    }
    weaponCheckAt_ = now + 0.4;
    const cs::Id cur = arsenal.current();
    const cs::Id prim = arsenal.inSlot(cs::Slot::Primary), pist = arsenal.inSlot(cs::Slot::Pistol);
    auto usable = [&](cs::Id w) {
        if (w == cs::Id::None) {
            return false;
        }
        auto& s = arsenal.slot(w);
        return s.clip > 0 || s.reserve > 0;
    };
    cs::Id want = cur;
    if (usable(prim)) {
        want = prim;
    } else if (usable(pist)) {
        want = pist;
    } else {
        want = cs::Id::Knife;
    }
    if (want != cur && !arsenal.reloading()) {
        arsenal.select(want);
    }
    if (!enemyVisible && cur != cs::Id::Knife &&
        arsenal.clip() < std::max(1, cs::def(cur).clip / 4) && arsenal.reserve() > 0) {
        c.reload = true;
    }
}

bool Bot::sniperRifle() const {
    const cs::Id c = arsenal.current();
    return c == cs::Id::AWP || c == cs::Id::Scout || c == cs::Id::SG550 || c == cs::Id::G3SG1;
}

bool Bot::listen(double now, const std::vector<Contact>& others) {
    if (now < hearAt_ || !nav_ || !nav_->ready()) {
        return false;
    }
    hearAt_ = now + 0.4;
    const Skill& sk = bot::skill(skill);
    const float stepRange = 300.f + 8.f * float(sk.maxHearVolume);
    if (now < noiseUntil_) {
        // Something loud went off (grenade, bomb): go and look, or hold the angle if camping.
        noiseUntil_ = 0;
        if (rnd() % 100u < 55u + unsigned(sk.maxHearVolume) / 2u) {
            const float nd = std::hypot(noise_[0] - origin[0], noise_[1] - origin[1]);
            if (now < holdUntil_ && (camper_ || ambush_) && nd > 300.f) {
                holdYaw_ = std::atan2(noise_[1] - origin[1], noise_[0] - origin[0]) * 57.29578f;
                return false;
            }
            const int nn = nav_->nearest(noise_, 250.f);
            if (nn >= 0 && crowd(nav_->node(nn).p, 350.f) < 2 && newGoalTo(nn)) {
                holdUntil_ = 0;
                ambush_ = false;
                hearAt_ = now + 4.0;
                return true;
            }
        }
    }
    const Contact* best = nullptr;
    float bd = 1e30f;
    bool gun = false;
    for (const Contact& o : others) {
        const bool foe = hostile(o);
        const bool mate =
            !foe && !ffa && o.alive && o.id != id && o.id != kActorPlayer && o.ct == ct && o.fired;
        if (!foe && !mate) {
            continue;
        }
        const float dx = o.pos[0] - origin[0], dy = o.pos[1] - origin[1],
                    d = std::sqrt(dx * dx + dy * dy);
        if (std::fabs(o.pos[2] - origin[2]) > 400.f || d < 150.f) {
            continue;
        }
        const bool step = foe && std::hypot(o.vel[0], o.vel[1]) > 140.f && !o.ducking &&
                          std::fabs(o.vel[2]) < 60.f;
        const bool jump = foe && !o.ducking && std::fabs(o.vel[2]) > 200.f;
        const float range = mate ? 1000.f
                            : (o.fired ? 1400.f
                                       : (step ? stepRange : (jump ? stepRange * 0.7f : 0.f)));
        if (d > range || d >= bd) {
            continue;
        }
        bd = d;
        best = &o;
        gun = o.fired;
    }
    if (!best) {
        return false;
    }
    if (best->ct == ct && !ffa && rnd() % 100u >= 35u) {
        return false;
    }
    if (rnd() % 100u >= 40u + unsigned(sk.maxHearVolume) / 2u) {
        return false;
    }
    if (now < holdUntil_ && (camper_ || ambush_) && (!gun || bd > 500.f)) {
        if (bd < 600.f) {
            holdYaw_ = std::atan2(best->pos[1] - origin[1], best->pos[0] - origin[0]) * 57.29578f;
        }
        return false;
    }
    const int n = nav_->nearest(best->pos, 250.f);
    if (n < 0 || crowd(nav_->node(n).p, 350.f) >= 2 || !newGoalTo(n)) {
        return false;
    }
    holdUntil_ = 0;
    ambush_ = false;
    hearAt_ = now + 4.0;
    return true;
}

void Bot::hearNoise(const float pos[3], float radius, int srcCt, int srcId, double now) {
    if (!alive || !combat_ || srcId == id || (!ffa && srcCt == (ct ? 1 : 0))) {
        return;
    }
    const Skill& sk = bot::skill(skill);
    const float reach = radius * (0.6f + 0.4f * std::min(1.f, float(sk.maxHearVolume) / 45.f));
    const float d = std::hypot(pos[0] - origin[0], pos[1] - origin[1]);
    if (d > reach || std::fabs(pos[2] - origin[2]) > 600.f) {
        return;
    }
    if (now < noiseUntil_ &&
        std::hypot(noise_[0] - origin[0], noise_[1] - origin[1]) <= d) {
        return;
    }
    for (int k = 0; k < 3; ++k) {
        noise_[k] = pos[k];
    }
    noiseUntil_ = now + 5.0;
    hearAt_ = std::min(hearAt_, now + 0.3);
}

void Manager::broadcastNoise(const float pos[3], float radius, int srcCt, int srcId, double now) {
    for (auto& b : bots_) {
        b->hearNoise(pos, radius, srcCt, srcId, now);
    }
}

int Bot::crowd(const float p[3], float radius) const {
    int n = 0;
    if (!squad_) {
        return n;
    }
    for (const auto& b : *squad_) {
        if (b.get() == this || !b->alive || (!ffa && b->ct != ct)) {
            continue;
        }
        const float* q = b->origin;
        if (nav_ && !b->path_.empty() && b->path_.back() < nav_->count()) {
            q = nav_->node(b->path_.back()).p;
        }
        if (std::hypot(q[0] - p[0], q[1] - p[1]) < radius && std::fabs(q[2] - p[2]) < 150.f) {
            ++n;
        }
    }
    return n;
}

void Bot::lookAt(float goalYaw, float goalPitch, float time, float maxSpeed, float dt) {
    const float limit = maxSpeed * time;
    const float dy = std::clamp(wrap180(yaw - goalYaw), -limit, limit);
    const float from = wrap180(yaw - dy);
    yaw = std::fmod(from + smoothDamp(dy, lookYawVel_, time, dt) + 720.f, 360.f);
    const float dp = std::clamp(pitch - goalPitch, -limit, limit);
    pitch = std::clamp(pitch - dp + smoothDamp(dp, lookPitchVel_, time, dt), -89.f, 89.f);
}

void Bot::faceThreat() {
    float eye[3];
    eyePos(eye);
    const float z[3] = {0, 0, 0};
    const float toEnemy =
        hasBase_ ? std::atan2(enemyBase_[1] - origin[1], enemyBase_[0] - origin[0]) : 0.f;
    float best = -1e9f;
    for (int i = 0; i < 16; ++i) {
        const float a = float(i) * 0.3926991f;
        const float to[3] = {eye[0] + std::cos(a) * 900.f, eye[1] + std::sin(a) * 900.f, eye[2]};
        float score = sweepWorld(*world_, eye, to, z, z).fraction;
        if (hasBase_ && !ffa) {
            score += 0.35f * std::cos(a - toEnemy);
        }
        if (score > best) {
            best = score;
            holdYaw_ = a * 57.29578f;
        }
    }
}

bool Bot::newGoalTo(int node) {
    spotGoal_ = false;
    path_.clear();
    pathFlags_.clear();
    pathIdx_ = 0;
    const int from = nav_->nearest(origin);
    std::vector<int> p;
    if (from < 0 || node < 0 || !nav_->findPath(from, node, p) || p.size() < 2) {
        return false;
    }
    path_ = p;
    pathIdx_ = 1;
    pathFlags_.assign(p.size(), 0);
    for (size_t i = 1; i < p.size(); ++i) {
        pathFlags_[i] = nav_->edgeFlags(p[i - 1], p[i]);
    }
    ++repaths;
    return true;
}

bool Bot::hideSpot() {
    if (!nav_ || !nav_->ready()) {
        return false;
    }
    const std::vector<int>& sp = nav_->spots();
    const std::vector<uint8_t>& sf = nav_->spotFlags();
    if (sp.empty() || sf.size() != sp.size()) {
        return false;
    }
    const float myD = std::hypot(lastSeen_[0] - origin[0], lastSeen_[1] - origin[1]);
    int best = -1;
    float bestD = 1e9f;
    for (size_t i = 0; i < sp.size(); ++i) {
        if (!(sf[i] & nav::kSpotCover)) {
            continue;
        }
        const float* a = nav_->node(sp[i]).p;
        const float d = std::hypot(a[0] - origin[0], a[1] - origin[1]);
        if (d < 120.f || d > 700.f || d >= bestD) {
            continue;
        }
        // Only hide somewhere further from the enemy than we are now.
        if (std::hypot(lastSeen_[0] - a[0], lastSeen_[1] - a[1]) <= myD) {
            continue;
        }
        best = sp[int(i)];
        bestD = d;
    }
    if (best < 0 || !newGoalTo(best)) {
        return false;
    }
    spotGoal_ = true;
    chasing_ = true;
    return true;
}

bool Bot::newGoal() {
    spotGoal_ = false;
    ambush_ = false;

    if (vipSelf && hasBase_ && !ffa) {
        nav_->nearby(ownBase_, 600.f, 120.f, nearTmp_);
        for (int tries = 0; tries < 8 && !nearTmp_.empty(); ++tries) {
            const int n = nearTmp_[size_t(rnd() % unsigned(nearTmp_.size()))];
            if (newGoalTo(n)) {
                return true;
            }
        }
    }
    if (vipTarget >= 0 && others_ && !ffa && (rnd() % 3u) != 0) {
        for (const Contact& o : *others_) {
            if (o.id != vipTarget || !o.alive) {
                continue;
            }
            if (std::hypot(o.pos[0] - origin[0], o.pos[1] - origin[1]) <
                (vipGuard ? 300.f : 150.f)) {
                break;
            }
            if (vipGuard) {
                nav_->nearby(o.pos, 300.f, 60.f, nearTmp_);
                for (int tries = 0; tries < 6 && !nearTmp_.empty(); ++tries) {
                    const int n = nearTmp_[size_t(rnd() % unsigned(nearTmp_.size()))];
                    const float* q = nav_->node(n).p;
                    if (std::hypot(q[0] - o.pos[0], q[1] - o.pos[1]) < 100.f) {
                        continue;
                    }
                    if (newGoalTo(n)) {
                        return true;
                    }
                }
            } else {
                const int n = nav_->nearest(o.pos, 300.f);
                if (n >= 0 && newGoalTo(n)) {
                    return true;
                }
            }
            break;
        }
    }

    if (combat_ && others_ && now_ - std::max(lastSeenT_, spawnT_) > 25.0 && (rnd() & 1u)) {
        std::vector<const Contact*> foes;
        for (const Contact& o : *others_) {
            if (hostile(o)) {
                foes.push_back(&o);
            }
        }
        if (!foes.empty()) {
            const Contact& f = *foes[size_t(rnd() % unsigned(foes.size()))];
            const int n = nav_->nearest(f.pos, 300.f);
            if (n >= 0 && crowd(f.pos, 400.f) == 0 &&
                std::hypot(f.pos[0] - origin[0], f.pos[1] - origin[1]) > 300.f && newGoalTo(n)) {
                lastSeenT_ = now_ - 20.0;
                return true;
            }
        }
    }

    if (others_ && !ffa && (rnd() % 8u) == 0) {
        for (const Contact& o : *others_) {
            if (o.id != kActorPlayer || !o.alive || o.ct != ct) {
                continue;
            }
            if (std::hypot(o.pos[0] - origin[0], o.pos[1] - origin[1]) < 350.f) {
                break;
            }
            nav_->nearby(o.pos, 300.f, 60.f, nearTmp_);
            for (int tries = 0; tries < 6 && !nearTmp_.empty(); ++tries) {
                const int n = nearTmp_[size_t(rnd() % unsigned(nearTmp_.size()))];
                const float* q = nav_->node(n).p;
                if (std::hypot(q[0] - o.pos[0], q[1] - o.pos[1]) < 100.f) {
                    continue;
                }
                if (newGoalTo(n)) {
                    return true;
                }
            }
            break;
        }
    }

    if (hasBase_ && !ffa && rusher_ && !sniperRifle() && (rnd() & 1u)) {
        nav_->nearby(enemyBase_, 900.f, 1500.f, nearTmp_);
        for (int tries = 0; tries < 8 && !nearTmp_.empty(); ++tries) {
            const int n = nearTmp_[size_t(rnd() % unsigned(nearTmp_.size()))];
            const float* q = nav_->node(n).p;
            if (std::hypot(q[0] - enemyBase_[0], q[1] - enemyBase_[1]) < 300.f ||
                crowd(q, 350.f) > 0) {
                continue;
            }
            if (newGoalTo(n)) {
                return true;
            }
        }
    }

    const std::vector<int>& sp = nav_->spots();
    const std::vector<uint8_t>& sf = nav_->spotFlags();
    const bool sniper = sniperRifle();
    if (!sp.empty() && sf.size() == sp.size() && rnd() % 4u < (camper_ || sniper ? 3u : 2u)) {
        const uint8_t want = sniper ? uint8_t(nav::kSpotGoodSniper | nav::kSpotIdealSniper)
                                    : uint8_t(nav::kSpotCover);
        for (int tries = 0; tries < 14; ++tries) {
            const size_t i = size_t(rnd() % unsigned(sp.size()));
            if (!(sf[i] & want)) {
                continue;
            }
            if (sniper && tries < 8 && !(sf[i] & nav::kSpotIdealSniper)) {
                continue;
            }
            const float* a = nav_->node(sp[i]).p;
            if (!sniper && !rusher_ && hasBase_ && !ffa && tries < 8 &&
                std::hypot(a[0] - ownBase_[0], a[1] - ownBase_[1]) > 1800.f) {
                continue;
            }
            if (std::hypot(a[0] - origin[0], a[1] - origin[1]) > 400.f && crowd(a, 450.f) == 0 &&
                newGoalTo(sp[i])) {
                spotGoal_ = true;
                return true;
            }
        }
    }
    path_.clear();
    pathFlags_.clear();
    pathIdx_ = 0;
    const int from = nav_->nearest(origin);
    if (from < 0) {
        return false;
    }
    std::vector<int> p;
    nav::Knowledge& K = kn();
    if (K.size() == nav_->count() && K.count() < K.size()) {
        for (int tries = 0; tries < 8; ++tries) {
            const int to = int(rnd() % unsigned(nav_->count()));
            if (K.known(to) || crowd(nav_->node(to).p, 500.f) > 0) {
                continue;
            }
            const float* a = nav_->node(from).p;
            const float* b = nav_->node(to).p;
            if ((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) < 300.f * 300.f) {
                continue;
            }
            if (!nav_->findPath(from, to, p) || p.size() < 2) {
                continue;
            }
            path_ = p;
            pathIdx_ = 1;
            pathFlags_.assign(p.size(), 0);
            for (size_t i = 1; i < p.size(); ++i) {
                pathFlags_[i] = nav_->edgeFlags(p[i - 1], p[i]);
            }
            ++repaths;
            return true;
        }
    }

    std::vector<int> bestP;
    float bestScore = -1.f;
    int found = 0;
    for (int tries = 0; tries < 8 && found < 3; ++tries) {
        const int to = int(rnd() % unsigned(nav_->count()));
        const float* a = nav_->node(from).p;
        const float* b = nav_->node(to).p;
        if ((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) < 600.f * 600.f) {
            continue;
        }
        if (!nav_->findPath(from, to, p) || p.size() < 2) {
            continue;
        }
        ++found;
        float score = crowd(b, 600.f) ? 0.f : 1e9f;
        if (others_ && !ffa) {
            for (const Contact& o : *others_) {
                if (o.id != id && o.alive && o.ct == ct) {
                    score = std::min(score, std::hypot(o.pos[0] - b[0], o.pos[1] - b[1]));
                }
            }
        }
        if (score > bestScore) {
            bestScore = score;
            bestP = p;
        }
    }
    if (bestP.empty()) {
        return false;
    }
    path_ = bestP;
    pathIdx_ = 1;
    pathFlags_.assign(path_.size(), 0);
    for (size_t i = 1; i < path_.size(); ++i) {
        pathFlags_[i] = nav_->edgeFlags(path_[i - 1], path_[i]);
    }
    ++repaths;
    return true;
}

UserCmd Bot::think(float dt, double now, const std::vector<Contact>& others) {
    UserCmd c;
    c.yaw = yaw;
    c.pitch = pitch;
    if (!alive) {
        return c;
    }
    others_ = &others;
    now_ = now;
    if (spawnT_ < 0) {
        spawnT_ = now;
    }
    const Skill& sk = bot::skill(skill);
    if (nav_ && nav_->ready() && now >= discoverAt_) {
        discoverAt_ = now + 0.2;
        nav::Knowledge& K = kn();
        if (K.size() != nav_->count()) {
            K.reset(nav_->count());
        }
        nav_->nearby(origin, 160.f, 60.f, nearTmp_);
        for (int n : nearTmp_) {
            K.mark(n);
        }
    }

    const Contact* en = combat_ ? findEnemy(now, others) : nullptr;
    manageWeapon(now, en != nullptr, c);
    if (en) {
        float eye[3];
        eyePos(eye);
        AimStyle as = kAim[std::clamp(skill, 0, kNumSkills - 1)];
        as.errDeg *= nerf::kAimError;
        as.headChance *= nerf::kHeadshot;
        as.recoilComp *= nerf::kRecoil;
        const cs::Id curW = arsenal.current();

        if (now >= aimRollAt_) {
            aimRollAt_ = now + 1.0 + 1.5 * double(rand01(rnd()));
            aimHead_ =
                rand01(rnd()) < as.headChance && curW != cs::Id::M3 && curW != cs::Id::XM1014;
        }

        if (histEnemy_ != en->id) {
            histEnemy_ = en->id;
            histN_ = 0;
        }
        if (histN_ == 0 || now - hist_[(histHead_ + kHist - 1) % kHist].t >= 0.05) {
            hist_[histHead_] = {now, {en->pos[0], en->pos[1], en->pos[2]}};
            histHead_ = (histHead_ + 1) % kHist;
            histN_ = std::min(histN_ + 1, kHist);
        }
        const float lag = std::clamp(sk.minAttackDelay * 0.15f + 0.04f, 0.05f, 0.20f);
        float dp[3] = {en->pos[0], en->pos[1], en->pos[2]};
        const double at = now - lag;
        double newerT = now;
        for (int i = 0; i < histN_; ++i) {
            const Hist& h = hist_[(histHead_ - 1 - i + 2 * kHist) % kHist];
            if (h.t <= at) {
                const float f = newerT > h.t ? float((at - h.t) / (newerT - h.t)) : 0.f;
                for (int k = 0; k < 3; ++k) {
                    dp[k] = h.p[k] + (dp[k] - h.p[k]) * f;
                }
                break;
            }
            newerT = h.t;
            for (int k = 0; k < 3; ++k) {
                dp[k] = h.p[k];
            }
        }
        if (sk.canPredict) {
            dp[0] += en->vel[0] * lag;
            dp[1] += en->vel[1] * lag;
        }
        const float headZ = contactEyeZ(*en) + 5.f, bodyZ = contactEyeZ(*en) - 9.f;
        const float dz = dp[2] - en->pos[2];
        float tgt[3] = {dp[0], dp[1], bodyZ + dz};
        if (aimHead_) {
            const float hp[3] = {en->pos[0], en->pos[1], headZ};
            if (visible(eye, hp)) {
                tgt[2] = headZ + dz;
            }
        }
        const float dx0 = tgt[0] - eye[0], dy0 = tgt[1] - eye[1], dz0 = tgt[2] - eye[2],
                    dist = std::sqrt(dx0 * dx0 + dy0 * dy0 + dz0 * dz0);

        if (now >= aimOffAt_) {
            aimOffAt_ = now + 0.30 + 0.60 * double(rand01(rnd()));
            const float enemySpd = std::hypot(en->vel[0], en->vel[1]);

            const float rangeScale = 0.15f + 0.85f * std::clamp(dist / 1000.f, 0.f, 1.f);
            const float maxOff = dist * std::tan(as.errDeg * rangeScale * 0.01745329f) *
                                 (1.f + enemySpd / 200.f + speed2D() / 300.f);
            for (int k = 0; k < 3; ++k) {
                aimOffGoal_[k] = (rand01(rnd()) * 2.f - 1.f) * maxOff * (k == 2 ? 0.6f : 1.f);
            }
        }
        const float drift = 0.22f + 0.12f * std::clamp(dist / 600.f, 0.f, 1.f);
        for (int k = 0; k < 3; ++k) {
            aimOff_[k] =
                aimOffGoal_[k] + smoothDamp(aimOff_[k] - aimOffGoal_[k], aimOffVel_[k], drift, dt);
            tgt[k] += aimOff_[k];
        }
        // Never aim into geometry. The lagged / predicted / offset point (or the chest, behind
        // low cover) can sit behind a wall even though the enemy is visible: fall back step by
        // step to the plain point, the real chest, then the eye line findEnemy() verified.
        {
            const float z0[3] = {0, 0, 0};
            auto clear = [&](const float* p) {
                const SweepResult r = sweepWorld(*world_, eye, p, z0, z0);
                return !(r.startsolid || r.hit);
            };
            if (!clear(tgt)) {
                for (int k = 0; k < 3; ++k) {
                    tgt[k] -= aimOff_[k];
                }
                if (!clear(tgt)) {
                    const float chest[3] = {en->pos[0], en->pos[1], bodyZ},
                                head[3] = {en->pos[0], en->pos[1], contactEyeZ(*en)};
                    const float* pick = clear(chest) ? chest : head;
                    for (int k = 0; k < 3; ++k) {
                        tgt[k] = pick[k];
                    }
                }
            }
        }
        const float hd = std::hypot(tgt[0] - eye[0], tgt[1] - eye[1]);
        const float wantYaw = std::atan2(tgt[1] - eye[1], tgt[0] - eye[0]) * 57.29578f,
                    wantPitch = -std::atan2(tgt[2] - eye[2], std::max(hd, 1.f)) * 57.29578f;

        const cs::Vec3 pn = arsenal.punch();
        const float goalYaw = wantYaw - pn.y * as.recoilComp,
                    goalPitch = wantPitch - pn.x * as.recoilComp;
        holdUntil_ = 0;
        ambush_ = false;
        const float dyaw = wrap180(goalYaw - yaw), dpitch = goalPitch - pitch;

        lookAt(goalYaw, goalPitch, kAimTime, kAimMaxSpeed, dt);
        moving_ = false;
        c.yaw = yaw;
        c.pitch = pitch;
        if (now - lastSeenT_ > 4.0) {
            say(now, "Enemy spotted.", 10.0);
        }
        lastSeenT_ = now;
        for (int k = 0; k < 3; ++k) {
            lastSeen_[k] = en->pos[k];
        }
        chasing_ = false;
        if (intel_) {
            for (int k = 0; k < 3; ++k) {
                intel_->pos[k] = en->pos[k];
            }
            intel_->at = now;
            intel_->spotter = id;
        }

        const cs::Id cur = arsenal.current();
        const bool gun = cur != cs::Id::Knife && cur != cs::Id::None && arsenal.clip() > 0;
        const float tol = std::max(1.5f, std::atan2(14.f, dist) * 57.29578f);
        bool crossClear = true;
        {
            const float yr = yaw * 0.01745329f, pr = pitch * 0.01745329f, cp = std::cos(pr);
            const float len = std::max(dist, 1.f) * 0.95f, z0[3] = {0, 0, 0};
            const float to[3] = {eye[0] + std::cos(yr) * cp * len, eye[1] + std::sin(yr) * cp * len,
                                 eye[2] - std::sin(pr) * len};
            const SweepResult cr = sweepWorld(*world_, eye, to, z0, z0);
            crossClear = !(cr.startsolid || cr.hit);
        }
        const bool aimed = crossClear && std::fabs(dyaw) < tol && std::fabs(dpitch) < tol * 1.5f;
        if (gun && aimed && now >= shootAt_ && !arsenal.reloading()) {
            const bool automatic = cs::def(cur).automatic;
            const bool sniper = cur == cs::Id::AWP || cur == cs::Id::Scout ||
                                cur == cs::Id::SG550 || cur == cs::Id::G3SG1;
            if (sniper && speed2D() > 30.f) {
                c.fire = false;
            } else if (automatic && dist >= 400.f) {
                if (now >= pauseUntil_ && now >= burstUntil_) {
                    const float f = std::clamp((dist - 400.f) / 800.f, 0.f, 1.f);
                    const float hi = 0.15f + 0.35f * f;
                    burstUntil_ = now + 0.15 + 0.25 * double(rand01(rnd()));
                    pauseUntil_ = burstUntil_ + 0.15 + double(hi - 0.15f) * double(rand01(rnd()));
                }
                c.fire = now < burstUntil_;
            } else {
                c.fire = true;
            }
            if (c.fire && !cs::def(cur).automatic) {
                c.fire = (tick_ & 1u) == 0;
            }
        }

        if (cur == cs::Id::Knife) {
            const float flat = std::hypot(dx0, dy0);
            c.forwardmove = flat > 36.f ? 1.f : 0.f;
            if (flat < 54.f && std::fabs(dz0) < 48.f && std::fabs(dyaw) < 30.f && now >= shootAt_ &&
                arsenal.canAttack()) {
                if (flat < 30.f && (rnd() & 3u) == 0) {
                    c.attack2 = true;
                } else {
                    c.fire = true;
                }
            }
            if (sk.canCircleStrafe && flat < 90.f) {
                c.sidemove = strafeDir_;
            }
            return c;
        }

        if (smokeNades > 0 && health < 40 && dist > 300.f && dist < 1100.f && now >= nadeAt_ &&
            wantNade == cs::Id::None) {
            nadeAt_ = now + 20.0;
            wantNade = cs::Id::Smoke;
            for (int k = 0; k < 3; ++k) {
                nadeTarget[k] = eye[k] + (en->pos[k] - eye[k]) * 0.45f;
            }
            nadeTarget[2] = en->pos[2];
        }

        const bool sniperGun = cur == cs::Id::AWP || cur == cs::Id::Scout || cur == cs::Id::SG550 ||
                               cur == cs::Id::G3SG1;
        if (sniperGun && dist > 450.f && arsenal.fov() >= 90 && now >= zoomAt_ &&
            !arsenal.reloading()) {
            c.attack2 = true;
            zoomAt_ = now + 1.0;
        }
        if (now >= duckRollAt_) {
            duckRollAt_ = now + 1.0 + 1.5 * double(rand01(rnd()));
            duckShoot_ = dist > 550.f && rand01(rnd()) < 0.65f;
        }
        const bool still = sniperGun || duckShoot_;

        c.forwardmove = 0.f;
        if (health < 35 && dist < 800.f) {
            c.forwardmove = -1.f;
            retreatUntil_ = now + 3.0;
            hideTried_ = false;
        } else if (duckShoot_ && !sniperGun) {
            c.duck = true;
        }
        if (now >= strafeUntil_) {
            strafeUntil_ = now + 0.5 + 1.0 * double(rnd() & 0xFF) / 255.0;
            strafeDir_ = (rnd() & 1u) ? 1.f : -1.f;
            static const unsigned kStrafeChance[kNumSkills] = {100, 100, 60, 45, 30, 100};
            strafeOn_ = sk.canCircleStrafe ||
                        rnd() % 100u < kStrafeChance[std::clamp(skill, 0, kNumSkills - 1)];
            const float hmn[3] = {-16, -16, -36}, hmx[3] = {16, 16, 36},
                        rx = std::sin(yaw * 0.01745329f), ry = -std::cos(yaw * 0.01745329f);
            for (int tries = 0; tries < 2; ++tries) {
                const float to[3] = {origin[0] + rx * strafeDir_ * 56.f,
                                     origin[1] + ry * strafeDir_ * 56.f, origin[2]};
                if (sweepWorld(*world_, origin, to, hmn, hmx).fraction >= 0.999f) {
                    break;
                }
                strafeDir_ = -strafeDir_;
                if (tries == 1) {
                    strafeDir_ = 0.f;
                }
            }
        }
        const float side = strafeOn_ && now > shootAt_ + 0.3 && !still ? strafeDir_ : 0.f;
        strafe_ += std::clamp(side - strafe_, -kStrafeRate * dt, kStrafeRate * dt);
        c.sidemove = strafe_;
        return c;
    }

    strafe_ = 0.f;

    if (combat_ && now >= nadeAt_ && lastSeenT_ > 0 && now - lastSeenT_ > 0.4 &&
        now - lastSeenT_ < 3.0 && (heNades > 0 || flashNades > 0 || smokeNades > 0)) {
        const float d = std::hypot(lastSeen_[0] - origin[0], lastSeen_[1] - origin[1]);
        nadeAt_ = now + 4.0;
        if (smokeNades > 0 && health < 60 && d > 250.f && d < 900.f) {
            nadeAt_ = now + 20.0;
            wantNade = cs::Id::Smoke;
            for (int k = 0; k < 3; ++k) {
                nadeTarget[k] = origin[k] + (lastSeen_[k] - origin[k]) * 0.6f;
            }
        } else if ((heNades > 0 || flashNades > 0) && d > 350.f && d < 750.f &&
                   int(rnd() % 10u) < (skill == 5 ? 4 : 3 - skill / 3)) {
            nadeAt_ = now + 30.0 + double(rnd() % 20u);
            wantNade = (heNades > 0 && (flashNades == 0 || (rnd() & 1u))) ? cs::Id::HEGrenade
                                                                          : cs::Id::Flashbang;
            say(now, "Fire in the hole!", 2.0);
            for (int k = 0; k < 3; ++k) {
                nadeTarget[k] = lastSeen_[k];
            }
        }
    }
    if (now - hurtAt_ < 0.4) {
        holdUntil_ = 0;
        ambush_ = false;
        const float dx = hurtFrom_[0] - origin[0], dy = hurtFrom_[1] - origin[1];
        if (std::hypot(dx, dy) > 1.f) {
            lookAt(std::atan2(dy, dx) * 57.29578f, 0.f, 0.11f, 720.f, dt);
        }
        if (lastSeenT_ < hurtAt_) {
            lastSeenT_ = hurtAt_;
            for (int k = 0; k < 3; ++k) {
                lastSeen_[k] = hurtFrom_[k];
            }
            chasing_ = false;
        }
        c.yaw = yaw;
        c.pitch = pitch;
        path_.clear();
        moving_ = false;
        return c;
    }
    if (combat_ && wander_ && now - lastSeenT_ > 2.0) {
        listen(now, others);
    }
    if (health < 50 && now < retreatUntil_ && !hideTried_) {
        hideTried_ = true;
        if (hideSpot()) {
            retreatUntil_ = 0;
            holdUntil_ = 0;
        }
    }
    if (health < 50 && now < retreatUntil_) {
        c.duck = true;
        holdYaw_ = yaw;
        holdUntil_ = now + 0.3;
        path_.clear();
        chasing_ = false;
        moving_ = false;
        c.yaw = yaw;
        c.pitch = pitch;
        return c;
    }
    if (!nav_ || !wander_ || !nav_->ready()) {
        return c;
    }
    jumpCool_ -= dt;
    retryT_ -= dt;

    const bool ordered = hasOrder && now - lastSeenT_ > 1.5;
    if (ordered) {
        holdUntil_ = 0;
        spotGoal_ = false;
        chasing_ = false;
        // Wide orders (a whole team sent to one point) give each bot its own spot on a ring around
        // it, so they spread out instead of stopping in a pile on the same approach path.
        float spot[3] = {orderPos[0], orderPos[1], orderPos[2]};
        if (orderRadius > 100.f) {
            const float ang = float(id) * 2.3999632f; // golden angle: neighbours land far apart
            spot[0] += std::cos(ang) * orderRadius * 0.7f;
            spot[1] += std::sin(ang) * orderRadius * 0.7f;
        }
        const bool inRing = std::hypot(orderPos[0] - origin[0], orderPos[1] - origin[1]) < orderRadius;
        const bool atSpot = orderRadius <= 100.f ? inRing
                                                  : (std::hypot(spot[0] - origin[0], spot[1] - origin[1]) < 90.f ||
                                                     (inRing && retryT_ > 0.f)); // no way closer: stay
        if (atSpot && std::fabs(orderPos[2] - origin[2]) < 100.f) {
            path_.clear();
            moving_ = false;
            stuckT_ = 0;
            lookAt(yaw + 25.f, 0.f, 0.4f, 90.f, dt);
            c.yaw = yaw;
            c.pitch = pitch;
            return c;
        }
        // Wedged on a ramp edge or a teammate: back off sideways with a hop, then path again.
        if (now - orderMarkAt > 2.0) {
            if (now - orderMarkAt < 2.5 &&
                std::hypot(origin[0] - orderMark[0], origin[1] - orderMark[1]) < 24.f) {
                unstickUntil = now + 0.5;
                ++unstickTries;
                path_.clear();
                retryT_ = 0;
            }
            orderMark[0] = origin[0];
            orderMark[1] = origin[1];
            orderMarkAt = now;
        }
        if (now < unstickUntil) {
            c.forwardmove = -0.6f;
            c.sidemove = unstickTries % 2 ? 1.f : -1.f;
            c.jump = onGround && now < unstickUntil - 0.3;
            c.yaw = yaw;
            c.pitch = pitch;
            return c;
        }
        int goal = orderRadius > 100.f ? nav_->nearest(spot, 300.f) : -1;
        if (goal < 0) {
            goal = nav_->nearest(orderPos, 400.f);
        }
        if (goal >= 0 && (path_.empty() || pathIdx_ >= path_.size() || path_.back() != goal) &&
            retryT_ <= 0.f) {
            if (!newGoalTo(goal)) {
                retryT_ = 1.f;
            }
        }
    }

    if (!ordered && combat_ && !chasing_ && now - lastSeenT_ < 6.0 && lastSeenT_ > 0) {
        chasing_ = true;
        if (camper_ || health < 60 || rnd() % 3u == 0) {
            // Hold the angle and wait for the enemy to come out instead of walking into them.
            holdYaw_ = std::atan2(lastSeen_[1] - origin[1], lastSeen_[0] - origin[0]) * 57.29578f;
            ambush_ = true;
            path_.clear();
            holdUntil_ = now + 3.0 + double(rnd() % 400u) / 100.0;
        } else {
            const int n = nav_->nearest(lastSeen_, 200.f);
            if (n >= 0 && crowd(lastSeen_, 250.f) < 2) {
                newGoalTo(n);
            }
        }
    }

    else if (!ordered && combat_ && intel_ && intel_->spotter != id && intel_->at > chasedIntel_ &&
             now - intel_->at < 8.0 && now - lastSeenT_ > 2.0) {
        chasedIntel_ = intel_->at;
        if (rnd() & 1u) {
            const int n = nav_->nearest(intel_->pos, 200.f);
            if (n >= 0 && crowd(intel_->pos, 350.f) == 0 && newGoalTo(n)) {
                holdUntil_ = 0;
                chasing_ = true;
                lastSeenT_ = now;
                for (int k = 0; k < 3; ++k) {
                    lastSeen_[k] = intel_->pos[k];
                }
                say(now, "Roger that.", 30.0);
            }
        }
    }
    if (!ordered && hasLoot && now >= lootAt_) {
        lootAt_ = now + 3.0;
        holdUntil_ = 0;
        const int n = nav_->nearest(loot, 80.f);
        if (n >= 0) {
            newGoalTo(n);
        }
    }

    if (!ordered && followHuman && others_ && !ffa && now - lastSeenT_ > 2.0) {
        constexpr float kLeash = 2200.f;
        for (const Contact& o : *others_) {
            if (o.id != kActorPlayer || !o.alive || o.ct != ct) {
                continue;
            }
            const float d = std::hypot(o.pos[0] - origin[0], o.pos[1] - origin[1]);
            if (d > kLeash && now >= followAt_) {
                followAt_ = now + 1.0;
                holdUntil_ = 0;
                nav_->nearby(o.pos, 200.f, 60.f, nearTmp_);
                for (int tries = 0; tries < 6 && !nearTmp_.empty(); ++tries) {
                    const int n = nearTmp_[size_t(rnd() % unsigned(nearTmp_.size()))];
                    const float* q = nav_->node(n).p;
                    if (std::hypot(q[0] - o.pos[0], q[1] - o.pos[1]) < 80.f) {
                        continue;
                    }
                    if (newGoalTo(n)) {
                        break;
                    }
                }
            }
            break;
        }
    }
    if (now < holdUntil_) {
        const float sweep = ambush_ || camper_ || sniperRifle() ? 20.f : 70.f;
        lookAt(holdYaw_ + sweep * std::sin(float(now) * 1.3f + float(id)), 0.f, 0.25f, 300.f, dt);
        moving_ = false;
        c.yaw = yaw;
        c.pitch = pitch;
        stuckT_ = 0;
        if (ambush_ && !sniperRifle()) {
            c.duck = true;
        }
        return c;
    }

    stuckT_ += dt;
    if (stuckT_ >= 0.5f) {
        const float mv = std::hypot(origin[0] - lastX_, origin[1] - lastY_);
        lastX_ = origin[0];
        lastY_ = origin[1];
        stuckT_ = 0;
        if (pathIdx_ < path_.size() && mv < 8.f) {
            ++stuck_;
        } else {
            stuck_ = 0;
        }
        if (stuck_ >= 4) {
            stuck_ = 0;
            ++stuckEvents;
            for (int k = 0; k < 3; ++k) {
                stuckAt[k] = origin[k];
            }
            stuckFlags = pathFlags_[pathIdx_];
            for (int k = 0; k < 3; ++k) {
                stuckTgt[k] = nav_->node(path_[pathIdx_]).p[k];
                stuckPrev[k] = nav_->node(path_[pathIdx_ - 1]).p[k];
            }
            path_.clear();
            retryT_ = 0;
        }
    }
    if (pathIdx_ >= path_.size()) {
        if (!path_.empty()) {
            ++goalsReached;
        }
        if (spotGoal_) {
            spotGoal_ = false;
            path_.clear();
            say(now, (camper_ || sniperRifle()) ? "I'm in position." : "Sector clear.", 25.0);
            faceThreat();
            ambush_ = true;
            holdUntil_ = now + (sniperRifle() ? 12.0 + double(rnd() % 1300u) / 100.0
                                : camper_     ? 10.0 + double(rnd() % 1000u) / 100.0
                                              : 5.0 + double(rnd() % 600u) / 100.0);
            return c;
        }
        if (retryT_ > 0.f) {
            return c;
        }
        if (!newGoal()) {
            retryT_ = 0.4f;
            return c;
        }
    }
    const float* t = nav_->node(path_[pathIdx_]).p;
    float dx = t[0] - origin[0], dy = t[1] - origin[1];
    float dist = std::hypot(dx, dy);
    if (dist < 24.f && std::fabs(t[2] - origin[2]) < 30.f) {
        if (++pathIdx_ >= path_.size()) {
            return c;
        }
        t = nav_->node(path_[pathIdx_]).p;
        dx = t[0] - origin[0];
        dy = t[1] - origin[1];
        dist = std::hypot(dx, dy);
    }
    if (dist > 180.f || t[2] - origin[2] > (pathFlags_[pathIdx_] & nav::kJump ? 55.f : 32.f) ||
        origin[2] - t[2] > 170.f) {
        path_.clear();
        retryT_ = 0;
        return c;
    }
    const float want = std::atan2(dy, dx) * 57.29578f;
    // Start turning the view toward the next leg before reaching the corner.
    float look = want;
    if (pathIdx_ + 1 < path_.size()) {
        const float* n = nav_->node(path_[pathIdx_ + 1]).p;
        const float next = std::atan2(n[1] - origin[1], n[0] - origin[0]) * 57.29578f;
        look += wrap180(next - want) * std::clamp((120.f - dist) / 96.f, 0.f, 0.6f);
    }
    lookAt(look, 0.f, 0.18f, 420.f, dt);
    c.yaw = yaw;
    c.pitch = pitch;

    float heading = want;
    if (world_) {
        const float hx = std::cos(want * 0.01745329f), hy = std::sin(want * 0.01745329f);
        for (const ActorBox& ab : world_->actors) {
            if (ab.id == id) {
                continue;
            }
            const float ox = (ab.box.mn[0] + ab.box.mx[0]) * 0.5f - origin[0],
                        oy = (ab.box.mn[1] + ab.box.mx[1]) * 0.5f - origin[1];
            const float oz = (ab.box.mn[2] + ab.box.mx[2]) * 0.5f - origin[2];
            if (std::fabs(oz) > 60.f) {
                continue;
            }
            const float ahead = ox * hx + oy * hy, side = ox * -hy + oy * hx;
            if (ahead > 0.f && ahead < 64.f && std::fabs(side) < 36.f) {
                heading += side > 0.f ? -50.f : 50.f;
                break;
            }
        }
    }
    const bool precise = (pathFlags_[pathIdx_] & nav::kJump) || stuck_ > 0 || dist < 40.f;
    if (!moving_ || precise) {
        moveYaw_ = heading;
    } else {
        moveYaw_ +=
            std::clamp(wrap180(heading - moveYaw_), -kMoveTurnRate * dt, kMoveTurnRate * dt);
    }
    moving_ = true;
    const float rel = wrap180(moveYaw_ - yaw) * 0.01745329f;
    c.forwardmove = std::cos(rel);
    c.sidemove = -std::sin(rel);
    if (pathFlags_[pathIdx_] & nav::kJump) {
        if (onGround && dist < 56.f && jumpCool_ <= 0.f) {
            c.jump = true;
            jumpCool_ = 0.5f;
        } else if (!onGround && dist < 90.f) {
            c.duck = true;
        }
    }
    if (!c.jump && stuck_ >= 2 && onGround && jumpCool_ <= 0.f) {
        c.jump = true;
        jumpCool_ = 0.7f;
    }
    return c;
}

void Bot::step(float dt, double now, const std::vector<Contact>& others) {
    if (!alive || remote) {
        return;
    }
    std::memcpy(prevOrigin, origin, sizeof origin);
    prevYaw = yaw;
    prevPitch = pitch;
    ++tick_;
    if (sleeping_ && !combat_) {
        return;
    }
    sleeping_ = false;
    const UserCmd c = think(dt, now, others);
    if (const float k = hitSlow.step(dt, onGround); k < 1.f) {
        pm_->scaleVelocityXY(k);
    }
    pm_->step(c, dt);
    std::memcpy(origin, pm_->origin(), sizeof origin);
    std::memcpy(velocity, pm_->velocity(), sizeof velocity);
    onGround = pm_->onGround();
    ducking = pm_->ducking();

    cs::PlayerInput in;
    in.onGround = onGround;
    in.ducking = ducking;
    in.speed2D = speed2D();
    in.attack = c.fire;
    in.attack2 = c.attack2;
    in.reload = c.reload;
    in.viewAngles = {c.pitch, c.yaw, 0};
    float e[3];
    eyePos(e);
    in.eye = {e[0], e[1], e[2]};
    ev_.sfx.clear();
    arsenal.update(now, in, ev_);
    if (!ev_.shots.empty()) {
        lastFire_ = now;
        shotsFired += int(ev_.shots.size());
    }
    pm_->setMaxSpeed(arsenal.maxSpeed() * speedScale);
    weapon = cs::name(arsenal.current());
    const bool idle = (!nav_ || !wander_) && !combat_ && c.forwardmove == 0 && c.sidemove == 0 &&
                      !c.jump && !c.duck && !c.fire && !c.reload;
    sleeping_ = idle && onGround && std::fabs(velocity[0]) < 0.5f &&
                std::fabs(velocity[1]) < 0.5f && std::fabs(velocity[2]) < 0.5f;
}

void Bot::setRemoteState(const float o[3], const float v[3], float yaw_, float pitch_, bool duck,
                         bool ground, const std::string& weaponName) {
    std::memcpy(origin, o, sizeof origin);
    std::memcpy(velocity, v, sizeof velocity);
    yaw = yaw_;
    pitch = pitch_;
    ducking = duck;
    onGround = ground;
    std::memcpy(prevOrigin, o, sizeof origin);
    prevYaw = yaw_;
    prevPitch = pitch_;
    if (!weaponName.empty()) {
        weapon = weaponName;
    }
}

void Bot::nudge(const PmWorld& w, float dx, float dy) {
    if (!pm_ || !alive || remote) {
        return;
    }
    const float h = ducking ? 18.f : 36.f;
    const float mn[3] = {-16.f, -16.f, -h}, mx[3] = {16.f, 16.f, h};
    const float e[3] = {origin[0] + dx, origin[1] + dy, origin[2]};
    SweepResult r = sweepWorld(w, origin, e, mn, mx);
    if (r.allsolid) {
        return;
    }
    origin[0] = r.endpos[0];
    origin[1] = r.endpos[1];
    pm_->setOrigin(origin[0], origin[1], origin[2]);
}

Box Bot::hull() const {
    if (!alive) {
        return Box{{0, 0, -1e6f}, {1, 1, -1e6f + 1}};
    }
    const float h = ducking ? 18.f : 36.f;
    return Box{{origin[0] - 16, origin[1] - 16, origin[2] - h},
               {origin[0] + 16, origin[1] + 16, origin[2] + h}};
}

float Bot::speed2D() const {
    return std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]);
}

float Bot::eyeHeight() const {
    return pm_ ? pm_->viewHeight() : 17.f;
}

int Manager::loadNames(const std::string& text) {
    std::vector<std::string> ct, t;
    int section = 0;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) {
            e = text.size();
        }
        std::string s = text.substr(pos, e - pos);
        const bool last = e == text.size();
        pos = e + 1;
        const size_t h = s.find('#');
        if (h != std::string::npos) {
            s.erase(h);
        }
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
            s.pop_back();
        }
        size_t a = 0;
        while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) {
            ++a;
        }
        s = s.substr(a);
        if (!s.empty()) {
            if (s[0] == '[') {
                std::string l;
                for (char ch : s) {
                    l += char(std::tolower(static_cast<unsigned char>(ch)));
                }
                section = l == "[ct]" ? 1 : l == "[t]" ? 2 : 0;
            } else {
                if (int(s.size()) > kMaxNameLen) {
                    s.resize(size_t(kMaxNameLen));
                }
                if (section != 2) {
                    ct.push_back(s);
                }
                if (section != 1) {
                    t.push_back(s);
                }
            }
        }
        if (last) {
            break;
        }
    }
    if (ct.empty() && t.empty()) {
        return 0;
    }
    if (!ct.empty()) {
        namesCT_ = std::move(ct);
    }
    if (!t.empty()) {
        namesT_ = std::move(t);
    }
    return int(namesCT_.size() + namesT_.size());
}

std::string Manager::pickName(bool ct) {
    const std::vector<std::string>& list = ct ? namesCT_ : namesT_;
    const int n = list.empty() ? int(sizeof kNames / sizeof kNames[0]) : int(list.size());
    auto at = [&](int i) { return list.empty() ? std::string(kNames[i]) : list[size_t(i)]; };
    auto taken = [&](const std::string& s) {
        for (const auto& b : bots_) {
            if (b->name == s) {
                return true;
            }
        }
        return false;
    };
    const int start = int(rnd() % unsigned(n));
    for (int i = 0; i < n; ++i) {
        const std::string s = at((start + i) % n);
        if (!taken(s)) {
            return s;
        }
    }
    for (int k = 1;; ++k) {
        const std::string s = "Bot" + std::to_string(k);
        if (!taken(s)) {
            return s;
        }
    }
}

Bot* Manager::add(PmWorld& world, const SpawnPicker& pick, bool ct, int skill_,
                  const std::string& name_) {
    if (int(bots_.size()) >= kMaxBots) {
        return nullptr;
    }
    float o[3];
    float yaw = 0;
    if (!pick(ct, o, yaw)) {
        return nullptr;
    }
    static const cs::Id tGuns[] = {cs::Id::AK47, cs::Id::AK47, cs::Id::Galil,
                                   cs::Id::MP5N, cs::Id::M3,   cs::Id::SG552};
    static const cs::Id ctGuns[] = {cs::Id::M4A1,  cs::Id::M4A1, cs::Id::AUG,
                                    cs::Id::Famas, cs::Id::MP5N, cs::Id::M3};
    const int ng = 6;
    std::unique_ptr<Bot> b(new Bot);
    std::string nm = name_.empty() ? pickName(ct) : name_.substr(0, size_t(kMaxNameLen));
    auto pickModel = [&](bool side) {
        const int base = side ? 4 : 0;
        int m = base + int(rnd() % 4u);
        if (m == reservedModel_) {
            int k = 1 + int(rnd() % 3u);
            m = base + ((m - base + k) % 4);
        }
        return m;
    };
    b->init(&world, nextId_++, ct, skill_ < 0 ? pickSkill() : skill_, nm, pickModel(ct), "knife");
    b->knivesOnly = knives_;
    b->followHuman = follow_;
    b->setAutoBhop(autoBhop_);
    for (const auto& kv : physinfo_) {
        b->setPhysinfo(kv.first.c_str(), kv.second.c_str());
    }
    b->eco.setMoney(startMoney_);
    b->giveLoadout((ct ? ctGuns : tGuns)[rnd() % unsigned(ng)]);
    b->buyNades();
    b->spawn(o, yaw);
    b->setNav(nav_, wander_);
    b->setCombat(combat_);
    b->ffa = ffa_;
    applyBases(*b);
    bots_.push_back(std::move(b));
    return bots_.back().get();
}

bool Manager::kickByName(const std::string& name, std::string& kicked) {
    auto lower = [](std::string s) {
        for (char& c : s) {
            c = char(std::tolower((unsigned char)c));
        }
        return s;
    };
    const std::string want = lower(name);
    for (size_t i = 0; i < bots_.size(); ++i) {
        if (lower(bots_[i]->name) == want) {
            kicked = bots_[i]->name;
            bots_.erase(bots_.begin() + long(i));
            return true;
        }
    }
    return false;
}

bool Manager::kickLast(std::string& kicked) {
    if (bots_.empty()) {
        return false;
    }
    kicked = bots_.back()->name;
    bots_.pop_back();
    return true;
}

void Manager::kickAll(bool keepRemote) {
    if (!keepRemote) {
        bots_.clear();
        return;
    }
    bots_.erase(std::remove_if(bots_.begin(), bots_.end(),
                               [](const std::unique_ptr<Bot>& b) { return !b->remote; }),
                bots_.end());
}

bool Manager::kickById(int id) {
    for (size_t i = 0; i < bots_.size(); ++i) {
        if (bots_[i]->id == id) {
            bots_.erase(bots_.begin() + long(i));
            return true;
        }
    }
    return false;
}

void Manager::setSkill(int s, Bot* only) {
    s = std::clamp(s, 0, kSkillMixed);
    if (only) {
        only->skill = s == kSkillMixed ? int(rnd() % unsigned(kNumSkills)) : s;
        return;
    }
    defaultSkill_ = s;
    for (auto& b : bots_) {
        b->skill = pickSkill();
    }
}

int Manager::count(bool ct) const {
    int n = 0;
    for (const auto& b : bots_) {
        n += b->ct == ct;
    }
    return n;
}

Bot* Manager::byId(int id) {
    for (auto& b : bots_) {
        if (b->id == id) {
            return b.get();
        }
    }
    return nullptr;
}

const Bot* Manager::byId(int id) const {
    for (const auto& b : bots_) {
        if (b->id == id) {
            return b.get();
        }
    }
    return nullptr;
}

Bot* Manager::byName(const std::string& name) {
    for (auto& b : bots_) {
        if (b->name == name) {
            return b.get();
        }
    }
    return nullptr;
}

void Manager::appendBoxes(std::vector<ActorBox>& out) const {
    for (const auto& b : bots_) {
        out.push_back({b->hull(), b->id});
    }
}

void Manager::tick(PmWorld& world, float dt, double now, const std::vector<Contact>& extra) {
    if (world.actors.size() != bots_.size() + 1) {
        world.actors.resize(1);
        appendBoxes(world.actors);
    }
    for (auto& b : bots_) {
        b->setKnowledge(ffa_ ? nullptr : &know_[b->ct ? 1 : 0]);
        b->setIntel(ffa_ ? nullptr : &intel_[b->ct ? 1 : 0]);
        b->setSquad(&bots_);
    }
    std::vector<Contact> all(extra);
    for (const auto& b : bots_) {
        all.push_back({b->id,
                       b->ct,
                       {b->origin[0], b->origin[1], b->origin[2]},
                       {b->velocity[0], b->velocity[1], b->velocity[2]},
                       b->ducking,
                       b->alive,
                       b->firedRecently(now)});
    }
    for (size_t i = 0; i < bots_.size(); ++i) {
        bots_[i]->step(dt, now, all);
        world.actors[i + 1] = {bots_[i]->hull(), bots_[i]->id};
        Contact& c = all[extra.size() + i];
        c = {bots_[i]->id,
             bots_[i]->ct,
             {bots_[i]->origin[0], bots_[i]->origin[1], bots_[i]->origin[2]},
             {bots_[i]->velocity[0], bots_[i]->velocity[1], bots_[i]->velocity[2]},
             bots_[i]->ducking,
             bots_[i]->alive,
             bots_[i]->firedRecently(now)};
    }
}

} // namespace bot
