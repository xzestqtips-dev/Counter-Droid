#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "game/pm_world.h"
#include "game/pm_glue.h"
#include "game/nav.h"
#include "game/weapons.h"
#include "game/hitslow.h"
#include "game/economy.h"
#include "platform/input.h"

namespace nade {
struct Smoke;
}

namespace bot {

struct Skill {
    float minXAimSpeed, maxXAimSpeed, minYAimSpeed, maxYAimSpeed;
    float minXAimOffset, maxXAimOffset, minYAimOffset, maxYAimOffset;
    float minAttackDelay, maxAttackDelay;
    float minSearchDelay, maxSearchDelay;
    float alwaysDetectDistance;
    bool canPredict, canCircleStrafe, canSearchItemsInCombat;
    float fov;
    int maxHearVolume;
};

constexpr int kNumSkills = 6;
constexpr int kSkillMixed = kNumSkills;
const Skill& skill(int nr);
const char* skillName(int nr);
int parseSkill(const std::string& s);

struct Contact {
    int id;
    bool ct;
    float pos[3];
    float vel[3];
    bool ducking;
    bool alive;
    bool fired = false;
};

inline float contactEyeZ(const Contact& c) {
    return c.pos[2] + (c.ducking ? 12.f : 17.f);
}

struct Intel {
    float pos[3] = {0, 0, 0};
    double at = -100;
    int spotter = -1;
};

constexpr int kMaxBots = 24;
constexpr int kMaxNameLen = 15;

class Bot {
public:
    float speedScale = 1.f;
    cs::HitSlow hitSlow;
    int lastHitGroup = 0;
    int id = 0;
    std::string name = "Bot";
    bool ct = false;
    int skill = 1;
    int model = 0;
    std::string weapon = "knife";
    bool alive = true;
    bool remote = false;

    int health = 100, kills = 0, deaths = 0;
    double diedAt = 0;
    cs::Arsenal arsenal;
    eco::Economy eco;
    int enemyId = -1;
    bool ffa = false;

    bool hostile(const Contact& c) const { return c.id != id && c.alive && (ffa || c.ct != ct); }

    int shotsFired = 0;

    struct NetVitals {
        int health = 100, armor = 0, clip = 0, reserve = 0, fov = 90;
        bool helmet = false, noAmmo = false, reloading = false;
    } net;

    int heNades = 0, flashNades = 0, smokeNades = 0;
    cs::Id wantNade = cs::Id::None;
    float nadeTarget[3] = {0, 0, 0};
    void buyNades();

    bool hasLoot = false;
    float loot[3] = {0, 0, 0};
    double blindUntil = 0;
    const nade::Smoke* smoke = nullptr;

    float origin[3] = {0, 0, 0}, velocity[3] = {0, 0, 0};
    float prevOrigin[3] = {0, 0, 0}, prevYaw = 0, prevPitch = 0;
    float yaw = 0, pitch = 0;
    bool onGround = false, ducking = false;

    float stepTimer = 0, airFallSpeed = 0;
    bool stepWasGround = true, stepLeft = false;

    Bot();
    ~Bot();
    Bot(const Bot&) = delete;
    Bot& operator=(const Bot&) = delete;

    void init(PmWorld* world, int id, bool ct, int skill, const std::string& name, int model,
              const std::string& weapon);
    void spawn(const float origin[3], float yaw);
    void setRemoteState(const float o[3], const float v[3], float yaw_, float pitch_, bool duck,
                        bool ground, const std::string& weaponName);
    UserCmd think(float dt, double now, const std::vector<Contact>& others);

    void setNav(const nav::Graph* g, bool wander) {
        if (g != nav_ || own_.size() != (g ? g->count() : 0)) {
            own_.reset(g ? g->count() : 0);
        }
        nav_ = g;
        wander_ = wander;
        if (!g || !wander) {
            path_.clear();
        }
        sleeping_ = false;
    }

    void setKnowledge(nav::Knowledge* k) { know_ = k; }

    void setBases(const float own[3], const float enemy[3]) {
        for (int k = 0; k < 3; ++k) {
            ownBase_[k] = own[k];
            enemyBase_[k] = enemy[k];
        }
        hasBase_ = true;
    }

    void setIntel(Intel* i) { intel_ = i; }

    void setSquad(const std::vector<std::unique_ptr<Bot>>* s) { squad_ = s; }

    void holdPosition(double until) {
        holdUntil_ = until;
        holdYaw_ = yaw;
        spotGoal_ = false;
    }

    int pathLeft() const { return int(path_.size()) - int(pathIdx_); }

    float stuckAt[3] = {0, 0, 0}, stuckTgt[3] = {0, 0, 0}, stuckPrev[3] = {0, 0, 0};
    uint8_t stuckFlags = 0;
    int goalsReached = 0, repaths = 0, stuckEvents = 0;
    void step(float dt, double now, const std::vector<Contact>& others);
    void respawn(const float origin[3], float yaw);
    bool knivesOnly = false;

    // Bomb orders: go to orderPos and stay within orderRadius of it (fighting still comes first).
    bool hasOrder = false;
    float orderPos[3] = {0, 0, 0}, orderRadius = 0;
    float orderMark[2] = {0, 0};
    double orderMarkAt = 0, unstickUntil = 0;
    int unstickTries = 0;

    int vipTarget = -1;
    bool vipGuard = false, vipSelf = false;
    void makeVip();
    bool followHuman = true;
    void giveLoadout(cs::Id primary);
    void buyGear();

    bool takeDamage(float dmg, int hitgroup, double now);

    void hurtBy(const float from[3], double now) {
        for (int k = 0; k < 3; ++k) {
            hurtFrom_[k] = from[k];
        }
        hurtAt_ = now;
    }

    void cheerKill(double now) { say(now, "Enemy down.", 4.0); }

    void knock(const float dv[3]) {
        if (pm_ && alive && !remote) {
            pm_->addVelocity(dv);
            sleeping_ = false;
        }
    }

    std::vector<PmGlue::Sound> takeSounds() {
        return pm_ ? pm_->takeSounds() : std::vector<PmGlue::Sound>();
    }

    std::vector<cs::ShotEvent>& shots() { return ev_.shots; }

    bool firedRecently(double now) const { return now - lastFire_ < 0.25; }

    bool reloadingNow() const { return remote ? net.reloading : arsenal.reloading(); }

    std::vector<std::string> takeRadio() {
        std::vector<std::string> r;
        r.swap(radio_);
        return r;
    }

    void setCombat(bool on) { combat_ = on; }

    void setPhysinfo(const char* k, const char* v) {
        if (pm_) {
            pm_->setPhysinfo(k, v);
        }
    }

    void setAutoBhop(bool on) {
        if (pm_) {
            pm_->setAutoBhop(on);
        }
    }

    void nudge(const PmWorld& w, float dx, float dy);
    Box hull() const;
    float speed2D() const;
    float eyeHeight() const;

private:
    std::unique_ptr<PmGlue> pm_;
    bool sleeping_ = false;

    const nav::Graph* nav_ = nullptr;
    bool wander_ = true;
    PmWorld* world_ = nullptr;
    nav::Knowledge own_, *know_ = nullptr;
    double discoverAt_ = 0, followAt_ = 0;
    std::vector<int> nearTmp_;
    Intel* intel_ = nullptr;
    double chasedIntel_ = -100;

    nav::Knowledge& kn() { return know_ ? *know_ : own_; }

    std::vector<int> path_;
    std::vector<uint8_t> pathFlags_;
    size_t pathIdx_ = 0;
    float retryT_ = 0, stuckT_ = 0, lastX_ = 0, lastY_ = 0, jumpCool_ = 0;
    int stuck_ = 0;
    uint32_t rng_ = 1;

    uint32_t rnd() {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return rng_;
    }

    bool newGoal();
    const std::vector<Contact>* others_ = nullptr;
    double now_ = 0, spawnT_ = -1;
    bool spotGoal_ = false;
    double holdUntil_ = 0, nadeAt_ = 0, lootAt_ = 0;
    float holdYaw_ = 0;
    bool newGoalTo(int node);
    const std::vector<std::unique_ptr<Bot>>* squad_ = nullptr;
    bool ambush_ = false;
    int crowd(const float p[3], float radius) const;
    void faceThreat();
    void lookAt(float goalYaw, float goalPitch, float time, float maxSpeed, float dt);

    bool combat_ = true;
    cs::Events ev_;
    double lastFire_ = -10, searchAt_ = 0, shootAt_ = 0, lastSeenT_ = -100, burstUntil_ = 0,
           pauseUntil_ = 0, strafeUntil_ = 0, noiseUntil_ = 0, weaponCheckAt_ = 0;
    float lastSeen_[3] = {0, 0, 0}, noise_[3] = {0, 0, 0}, strafeDir_ = 1.f;
    bool chasing_ = false;
    uint32_t tick_ = 0;

    struct Hist {
        double t;
        float p[3];
    };

    static constexpr int kHist = 16;
    Hist hist_[kHist];
    int histHead_ = 0, histN_ = 0, histEnemy_ = -1;
    float lookYawVel_ = 0, lookPitchVel_ = 0, aimOff_[3] = {0, 0, 0}, aimOffGoal_[3] = {0, 0, 0};
    float aimOffVel_[3] = {0, 0, 0}, moveYaw_ = 0, strafe_ = 0;
    bool moving_ = false;
    double aimOffAt_ = 0, aimRollAt_ = 0;
    bool aimHead_ = false;

    std::vector<std::string> radio_;
    double radioAt_ = -100, zoomAt_ = 0, duckRollAt_ = 0, retreatUntil_ = 0;
    bool camper_ = false, duckShoot_ = false, strafeOn_ = false, hideTried_ = false;
    bool hideSpot();
    float hurtFrom_[3] = {0, 0, 0};
    double hurtAt_ = -100;

    bool rusher_ = false, hasBase_ = false;
    float ownBase_[3] = {0, 0, 0}, enemyBase_[3] = {0, 0, 0};
    double hearAt_ = 0;
    bool sniperRifle() const;
    bool listen(double now, const std::vector<Contact>& others);

public:
    // A world sound (explosion, bomb) reached this bot. srcCt: 1 = CT, 0 = T, -1 = everyone.
    void hearNoise(const float pos[3], float radius, int srcCt, int srcId, double now);

private:
    void say(double now, const char* text, double cooldown = 5.0);
    const Contact* findEnemy(double now, const std::vector<Contact>& others);
    bool inFov(const float p[3]) const;
    bool visible(const float eye[3], const float to[3]) const;
    void eyePos(float e[3]) const;
    void manageWeapon(double now, bool enemyVisible, UserCmd& c);
};

using SpawnPicker = std::function<bool(bool ct, float origin[3], float& yaw)>;

class Manager {
public:
    Bot* add(PmWorld& world, const SpawnPicker& pick, bool ct, int skill = -1,
             const std::string& name = std::string());
    bool kickByName(const std::string& name, std::string& kicked);
    bool kickLast(std::string& kicked);
    void kickAll(bool keepRemote = false);
    bool kickById(int id);
    void setSkill(int skill, Bot* only = nullptr);

    int defaultSkill() const { return defaultSkill_; }

    void setReservedModel(int m) { reservedModel_ = m; }

    void setStartMoney(int m) { startMoney_ = m; }

    void setPhysinfo(const char* k, const char* v) {
        physinfo_[k] = v;
        for (auto& b : bots_) {
            b->setPhysinfo(k, v);
        }
    }

    void setAutoBhop(bool on) {
        autoBhop_ = on;
        for (auto& b : bots_) {
            b->setAutoBhop(on);
        }
    }

    void setBases(const float t[3], const float ct[3]) {
        for (int k = 0; k < 3; ++k) {
            base_[0][k] = t[k];
            base_[1][k] = ct[k];
        }
        haveBase_ = true;
        for (auto& b : bots_) {
            applyBases(*b);
        }
    }

    void setFollowHuman(bool on) {
        follow_ = on;
        for (auto& b : bots_) {
            b->followHuman = on;
        }
    }

    void setKnivesOnly(bool on) {
        knives_ = on;
        for (auto& b : bots_) {
            b->knivesOnly = on;
        }
    }

    int loadNames(const std::string& text);

    const std::vector<std::unique_ptr<Bot>>& bots() const { return bots_; }

    int count() const { return int(bots_.size()); }

    int count(bool ct) const;
    Bot* byId(int id);
    const Bot* byId(int id) const;
    Bot* byName(const std::string& name);
    void broadcastNoise(const float pos[3], float radius, int srcCt, int srcId, double now);

    void tick(PmWorld& world, float dt, double now, const std::vector<Contact>& extra);

    void setCombat(bool on) {
        combat_ = on;
        for (auto& b : bots_) {
            b->setCombat(on);
        }
    }

    void setFreeForAll(bool on) {
        ffa_ = on;
        for (auto& b : bots_) {
            b->ffa = on;
        }
    }

    void appendBoxes(std::vector<ActorBox>& out) const;

    void seed(uint32_t s) { rng_ = s ? s : 1; }

    void setNav(const nav::Graph* g) {
        nav_ = g;
        know_[0].reset(g ? g->count() : 0);
        know_[1].reset(g ? g->count() : 0);
        for (auto& b : bots_) {
            b->setNav(g, wander_);
        }
    }

    float discovered(bool ct) const { return know_[ct ? 1 : 0].fraction(); }

    void setWander(bool on) {
        wander_ = on;
        for (auto& b : bots_) {
            b->setNav(nav_, on);
        }
    }

private:
    const nav::Graph* nav_ = nullptr;
    bool wander_ = true, combat_ = true, ffa_ = false;
    Intel intel_[2];
    nav::Knowledge know_[2];
    std::vector<std::unique_ptr<Bot>> bots_;
    int nextId_ = 1;
    int defaultSkill_ = 1;

    int pickSkill() {
        return defaultSkill_ == kSkillMixed ? int(rnd() % unsigned(kNumSkills)) : defaultSkill_;
    }

    int startMoney_ = 800;
    bool knives_ = false;
    bool follow_ = true;
    bool autoBhop_ = false;
    std::map<std::string, std::string> physinfo_;
    int reservedModel_ = -1;
    uint32_t rng_ = 0xB0757u;

    uint32_t rnd() {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return rng_;
    }

    std::string pickName(bool ct);
    float base_[2][3] = {{0, 0, 0}, {0, 0, 0}};
    bool haveBase_ = false;

    void applyBases(Bot& b) const {
        if (haveBase_) {
            b.setBases(base_[b.ct ? 1 : 0], base_[b.ct ? 0 : 1]);
        }
    }

    std::vector<std::string> namesCT_, namesT_;
};

} // namespace bot
