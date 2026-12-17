#pragma once
#include <map>
#include "platform/input.h"
#include "game/pm_world.h"
#include "game/pm_glue.h"
#include "game/weapons.h"
#include "game/camshake.h"
#include "game/brass.h"
#include "game/economy.h"
#include "game/bot.h"
#include "game/nav.h"
#include "game/gamemode.h"
#include "game/drops.h"
#include "game/grenades.h"
#include "map/map.h"
#include "render/decal.h"
#include "render/mdl.h"
#include "render/puff.h"
#include <memory>
#include <string>
#include <vector>

struct PlayerState {
    float origin[3] = {0, 0, 0};
    float velocity[3] = {0, 0, 0};
    float yaw = 0, pitch = 0;
    bool onGround = false, ducking = false;
};

struct ShotLog {
    cs::Id weapon;
    cs::Vec3 from, to;
    int penetrations = 0;
};

struct Target {
    float pos[3];
    float yaw;
    bool ct;
    int health = 100;
    float dead = 0;
};

class Game {
public:
    void init(const std::string &assets = "",
              const std::string &mapName = "de_dust2",
              bool debugLoadout = true);

    const map::Map *map() const {
        return hasMap_ ? &map_ : nullptr;
    }

    float viewHeight() const {
        return pm_.viewHeight() + eyeOffset_;
    }

    int waterLevel() const {
        return pm_.waterLevel();
    }

    static constexpr float kStandEase = 0.1f;
    void respawn(bool ct);

    bool takeSpawnYaw(float &yaw) {
        if (!spawnYawPending_) {
            return false;
        }
        spawnYawPending_ = false;
        yaw = spawnYaw_;
        return true;
    }

    void tick(const UserCmd &cmd, float dt);
    void onCommand(const std::string &cmd);

    const PlayerState &player() const {
        return player_;
    }

    const PmWorld &world() const {
        return world_;
    }

    void debugSetOrigin(float x, float y, float z) {
        pm_.setOrigin(x, y, z);
        tick(UserCmd{}, 0.0f);
    }

    const eco::Economy &economy() const {
        return eco_;
    }

    eco::Economy &economy() {
        return eco_;
    }

    int health() const {
        return health_;
    }

    void setTargets(std::vector<Target> t) {
        targets_ = std::move(t);
    }

    const std::vector<Target> &targets() const {
        return targets_;
    }

    void damageTarget(int i, int dmg, bool reward = true);
    void hurt(int dmg, bool useArmor);

    int money() const {
        return eco_.money();
    }

    eco::Team team() const {
        return ct_ ? eco::Team::CT : eco::Team::T;
    }

    bool isCT() const {
        return ct_;
    }

    float buyTimeLeft() const {
        return buyTimeLeft_;
    }

    bool inBuyZone() const;

    bool canShop() const {
        return !dead_ && buyTimeLeft_ > 0.f && inBuyZone() && !youAreVip();
    }

    bool weaponInReach() const;

    eco::Result lastBuyResult() const {
        return lastBuy_;
    }

    unsigned buySerial() const {
        return buySerial_;
    }

    void newGame(bool ct, int bots = 0, int botSkill = 1);
    void newRound();

    void killedWith(cs::Id weapon) {
        eco_.onKill(weapon);
    }

    int endRound(bool won, bool bombWin = false) {
        return eco_.onRoundEnd(won, bombWin);
    }

    struct Loadout {
        cs::Id primary = cs::Id::None, pistol = cs::Id::None;
        int he = 0, flash = 0, smoke = 0;
        bool vest = false, helm = false, defuser = false, nvgs = false, valid = false;
    };

    const Loadout &lastLoadout() const {
        return lastLoadout_;
    }

    const Loadout &favoriteLoadout() const {
        return favorite_;
    }

    bool autoBuyEnabled() const {
        return autoBuy_;
    }

    std::string loadoutText() const;
    void setLoadoutText(const std::string &text);

    bool takeLoadoutDirty() {
        const bool d = loadoutDirty_;
        loadoutDirty_ = false;
        return d;
    }

    static std::string describeLoadout(const Loadout &l);

    void startMatch(const gm::Config &cfg, bool ct, int botSkill = 1);

    bool modeActive() const {
        return active_;
    }

    const gm::Config &modeConfig() const {
        return cfg_;
    }

    bool freeForAll() const {
        return active_ && gm::isFfa(cfg_.mode);
    }

    bool roundBased() const {
        return active_ && gm::roundBased(cfg_.mode);
    }

    bool vipMode() const {
        return active_ && cfg_.mode == gm::Mode::Vip;
    }

    int vipId() const {
        return vipId_;
    }

    bool youAreVip() const {
        return vipMode() && vipId_ == 0;
    }

    std::string vipName() const;
    int lmsAlive() const;

    gm::Phase phase() const {
        return phase_;
    }

    float phaseTimeLeft() const {
        return phaseT_ > 0.f ? phaseT_ : 0.f;
    }

    int roundNumber() const {
        return round_;
    }

    int teamWins(bool ct) const {
        return wins_[ct ? 1 : 0];
    }

    int aliveCount(bool ct) const;
    int aliveHealth(bool ct) const;

    bool canNewRound() const {
        return active_ && cfg_.mode == gm::Mode::Classic && dead_ && phase_ == gm::Phase::Live &&
               netRole_ == 0 && !noBots_;
    }

    bool newRoundNow();

    const std::string &banner() const {
        return banner_;
    }

    struct Standing {
        std::string name;
        int kills, deaths;
        bool you, ct;
        bool alive = true, bot = true;
    };

    std::vector<Standing> standings() const;

    struct MatchSummary {
        int winner = -1, wins[2] = {0, 0}, mvp = -1, mostKills = -1;
        std::vector<Standing> table;
    };

    MatchSummary matchSummary() const;

    bool inputLocked() const {
        return active_ && (phase_ == gm::Phase::Freeze || phase_ == gm::Phase::MatchEnd);
    }

    void setPlayerModel(int m) {
        playerModel_ = m;
        bots_.setReservedModel(m);
    }

    int playerModel() const {
        return playerModel_;
    }

    bot::Bot *addBot(bool ct, int skill = -1, const std::string &name = std::string());

    void setNoBots(bool on) {
        noBots_ = on;
    }

    bool noBots() const {
        return noBots_;
    }

    bot::Bot *addRemote(bool ct, const std::string &name, int model);

    void setRemoteState(int id,
                        const float origin[3],
                        const float vel[3],
                        float yaw,
                        float pitch,
                        bool ducking,
                        bool onGround,
                        const std::string &weapon,
                        bool alive = true);
    void removeRemote(int id);

    void removeAllRemotes() {
        bots_.kickAll(false);
        syncActors();
    }

    struct NetHit {
        int victim;
        float dmg;
        int hitgroup;
        cs::Id weapon;
    };

    struct NetShot {
        cs::Id weapon;
        float o[3], f[3];
    };

    void setNetOut(bool on) {
        netOut_ = on;
        if (!on) {
            netHits_.clear();
            netShots_.clear();
            netNades_.clear();
        }
    }

    std::vector<NetHit> takeNetHits() {
        std::vector<NetHit> v;
        v.swap(netHits_);
        return v;
    }

    std::vector<NetShot> takeNetShots() {
        std::vector<NetShot> v;
        v.swap(netShots_);
        return v;
    }

    struct ShotSound {
        cs::Id id;
        bool silenced;
        float pos[3];
    };

    struct WorldSound {
        std::string name;
        float pos[3];
        float volume, attenuation, pitch;
        bool local;
    };

    std::vector<WorldSound> takeWorldSounds() {
        std::vector<WorldSound> v;
        v.swap(worldSounds_);
        return v;
    }

    std::vector<ShotSound> takeShotSounds() {
        std::vector<ShotSound> v;
        v.swap(shotSounds_);
        return v;
    }

    bool netHitMe(int attackerActor, float dmg, int hitgroup, cs::Id weapon);

    void netKill(int killerActor, int victimActor, cs::Id weapon, bool headshot);

    struct NetRound {
        int phase, winner;
        bool clock;
        int round, wins[2];
        float phaseT;
        std::string banner;
    };

    struct NetDrop {
        bool taken;
        unsigned uid;
        cs::Id id;
        int clip, reserve;
        float pos[3], vel[3], yaw;
    };

    void setNetRole(int r) {
        netRole_ = r;
    }

    void setNetId(int id) {
        netId_ = id;
    }

    unsigned matchSerial() const {
        return matchSerial_;
    }

    std::vector<NetRound> takeNetRound() {
        std::vector<NetRound> v;
        v.swap(netRounds_);
        return v;
    }

    std::vector<NetDrop> takeNetDrops() {
        std::vector<NetDrop> v;
        v.swap(netDrops_);
        return v;
    }

    void netRoundIn(const NetRound &n);
    void netDropCreate(unsigned uid,
                       cs::Id id,
                       int clip,
                       int reserve,
                       const float pos[3],
                       const float vel[3],
                       float yaw);
    void netDropTaken(unsigned uid);

    struct NetNade {
        bool boom;
        cs::Id id;
        unsigned uid;
        float pos[3], fwd[3];
        float age;
        bool drop;
    };

    std::vector<NetNade> takeNetNades() {
        std::vector<NetNade> v;
        v.swap(netNades_);
        return v;
    }

    void netNadeIn(int actor, const NetNade &n, float delaySec);
    void switchTeam(bool ct);
    void remoteShot(int actor, cs::Id weapon, const float origin[3], const float fwd[3]);

    const std::vector<std::unique_ptr<bot::Bot>> &bots() const {
        return bots_.bots();
    }

    bot::Manager &botManager() {
        return bots_;
    }

    const nav::Graph &nav() const {
        return nav_;
    }

    static constexpr float kRespawnDelay = 3.f;
    static constexpr int kTargetBase = 1000;

    int armor() const {
        return eco_.armor();
    }

    unsigned painSerial() const {
        return painSerial_;
    }

    const float *painFrom() const {
        return painFrom_;
    }

    bool dead() const {
        return dead_;
    }

    void spectateFor(float sec) {
        joinWait_ = sec;
        if (sec > 0.f) {
            dead_ = true;
            health_ = 0;
            diedAt_ = time_;
            killedBy_.valid = false;
            killerId_ = 0;
        }
    }

    float joinWait() const {
        return joinWait_;
    }

    bool changeMap(const std::string &assets, const std::string &mapName);

    struct KilledBy {
        bool valid = false;
        std::string name;
        cs::Id weapon = cs::Id::None;
        bool headshot = false;
        int distance = 0;
    };

    const KilledBy &killedBy() const {
        return killedBy_;
    }

    int killerId() const {
        return killerId_;
    }

    float deadFor() const {
        return dead_ ? float(time_ - diedAt_) : 0.f;
    }

    const bot::Bot *killerBot() const {
        return killerId_ > 0 ? bots_.byId(killerId_) : nullptr;
    }

    void clipCamera(const float from[3], float to[3]) const;

    void setPlayerName(const std::string &n) {
        playerName_ = n.empty() ? std::string("You") : n;
    }

    int kills() const {
        return kills_;
    }

    int deaths() const {
        return deaths_;
    }

    struct KillEvent {
        std::string killer, victim, weapon;
        bool headshot, killerCt, victimCt, killerYou, victimYou;
    };

    struct DmgDealt {
        int dmg;
        bool headshot;
    };

    std::vector<DmgDealt> takeDmgDealt() {
        std::vector<DmgDealt> v;
        v.swap(dmgDealt_);
        return v;
    }

    struct RadioMsg {
        std::string name, text;
        bool ct, ffa;
    };

    std::vector<RadioMsg> takeRadio() {
        std::vector<RadioMsg> v;
        for (const auto &b : bots_.bots()) {
            for (std::string &t : b->takeRadio()) {
                double &last = radioAt_[b->ffa ? 0 : (b->ct ? 1 : 0)];
                const bool urgent =
                    t.rfind("Fire in the hole", 0) == 0 || t.rfind("Taking fire", 0) == 0;
                if (time_ - last < (urgent ? 2.0 : 8.0)) {
                    continue;
                }
                last = time_;
                v.push_back({b->name, std::move(t), b->ct, b->ffa});
            }
        }
        return v;
    }

    std::vector<KillEvent> takeKillEvents() {
        std::vector<KillEvent> v;
        v.swap(killEvents_);
        return v;
    }

    struct KillMsg {
        std::string text;
        float age;
        bool youKilled, youDied;
    };

    const std::vector<KillMsg> &killFeed() const {
        return feed_;
    }

    bool damage(int attacker, int victim, float dmg, int hitgroup, cs::Id weapon);

    void teleportPlayer(float x, float y, float z, float yaw, float pitch) {
        pm_.setOrigin(x, y, z);
        player_.origin[0] = x;
        player_.origin[1] = y;
        player_.origin[2] = z;
        spawnYaw_ = yaw;
        spawnYawPending_ = true;
        (void)pitch;
    }

    void ensureNav();
    void startNavPrebuild();
    struct NavJob;
    std::shared_ptr<NavJob> navJob_;

    const std::vector<WeaponDrop> &drops() const {
        return drops_;
    }

    bool dropWeapon();
    std::string lookedAtName() const;
    std::string droppableName() const;
    bool pickupWeapon(bool swap);

    cs::Arsenal &arsenal() {
        return arsenal_;
    }

    const cs::Arsenal &arsenal() const {
        return arsenal_;
    }

    cs::Events takeEvents();

    const std::vector<ShotLog> &shotLog() const {
        return shotLog_;
    }

    cs::Vec3 viewPunch() const {
        cs::Vec3 p = arsenal_.punch();
        p.x += shake_.punchPitch();
        p.z += shake_.punchRoll();
        return p;
    }

    void cameraShakeOffset(float o[3]) const {
        shake_.offset(o);
    }

    camshake::CamShake &camShake() {
        return shake_;
    }

    const std::vector<decal::Instance> &decals() const {
        return decals_;
    }

    void clearDecals() {
        decals_.clear();
    }

    bool blastLight(float pos[3], float &level) const {
        const double a = time_ - blastAt_;
        if (a < 0 || a > 0.45) {
            return false;
        }
        for (int i = 0; i < 3; ++i) {
            pos[i] = blastPos_[i];
        }
        level = float(1.0 - a / 0.45);
        return true;
    }

    const std::vector<puff::Instance> &puffs() const {
        return puffs_;
    }

    const std::vector<WeaponDrop> &nadeBodies() const {
        return nadeBodies_;
    }

    float flashAmount() const;
    float smokeAmount() const;

    void ejectBrass(brass::Shell s,
                    const float port[3],
                    const float fwd[3],
                    const float right[3],
                    const float up[3]);
    void ejectBrassFrom(brass::Shell s,
                        const float port[3],
                        const float vel[3],
                        const float fwd[3],
                        const float right[3],
                        const float up[3],
                        float yaw);
    void setRemoteVitals(int id,
                         int health,
                         int armor,
                         bool helmet,
                         int clip,
                         int reserve,
                         bool noAmmo,
                         int fov,
                         bool reloading);
    void updateEffects(float dt);

    const std::vector<brass::Casing> &casings() const {
        return brass_.casings();
    }

    std::vector<brass::Bounce> takeBrassBounces() {
        return brass_.takeBounces();
    }

    const mdl::Model *hitModel() const {
        return hbReady_ ? &hbModel_ : nullptr;
    }

    void clearActorPoses() {
        actorPose_.clear();
        actorXf_.clear();
    }

    void setActorPose(int id,
                      const std::vector<mdl::Mat34> &bones,
                      const float *pos = nullptr,
                      float yaw = 0.f) {
        actorPose_[id] = bones;
        if (pos) {
            DrawXf x;
            x.pos[0] = pos[0];
            x.pos[1] = pos[1];
            x.pos[2] = pos[2];
            x.yaw = yaw;
            actorXf_[id] = x;
        }
    }

private:
    bool traceRay(const cs::Vec3 &a, const cs::Vec3 &b, cs::TraceHit &out) const;
    mutable int shooter_ = -1;
    int killerId_ = 0;
    KilledBy killedBy_;
    unsigned painSerial_ = 0;
    float painFrom_[2] = {0, 0};
    std::string playerName_ = "You";
    camshake::CamShake shake_;
    int kills_ = 0, deaths_ = 0;
    bool dead_ = false;
    double diedAt_ = 0;
    void killPlayer();

    std::vector<WeaponDrop> drops_;
    uint32_t dropRng_ = 0xD40Fu;
    bool useWas_ = false;

    float dropRnd() {
        dropRng_ ^= dropRng_ << 13;
        dropRng_ ^= dropRng_ >> 17;
        dropRng_ ^= dropRng_ << 5;
        return float(dropRng_ & 0xFFFFu) / 65535.f;
    }

    void spawnDrop(cs::Id id,
                   int clip,
                   int reserve,
                   const float pos[3],
                   const float vel[3],
                   float yaw,
                   float pickupDelay,
                   bool byPlayer = false,
                   unsigned uid = 0);
    void dropOnDeath(const cs::Arsenal &a,
                     const float origin[3],
                     float yaw,
                     const float velocity[3],
                     bool removeFromArsenal,
                     cs::Arsenal *mut,
                     bool byPlayer = false);
    void updateDrops(float dt);
    void pickupTick(bool use);
    bool takeDrop(size_t index, bool swap);
    std::vector<KillMsg> feed_;
    std::vector<KillEvent> killEvents_;
    std::vector<DmgDealt> dmgDealt_;
    int netRole_ = 0, netId_ = 0;
    unsigned matchSerial_ = 0, dropSeq_ = 0;
    mutable std::vector<float> spawnFloor_;
    bool swapSpawns_ = false, suppressDropEv_ = false;
    int sentPhase_ = -1, sentRound_ = -1, lastWinner_ = -1;
    float clockT_ = 0;
    std::vector<NetRound> netRounds_;
    std::vector<NetDrop> netDrops_;
    void netRoundEmit(float dt);
    void applyRoundEnd(int winner);
    bool netOut_ = false;
    std::vector<NetHit> netHits_;
    std::vector<NetShot> netShots_;
    std::vector<NetNade> netNades_;
    unsigned nadeSeq_ = 0;
    bool teamBlocks(int attacker, int victim);
    std::vector<ShotSound> shotSounds_;
    std::vector<WorldSound> worldSounds_;
    uint32_t sndRng_ = 0x5EED5EEDu;
    std::string deathSound();

    uint32_t sndNext() {
        sndRng_ ^= sndRng_ << 13;
        sndRng_ ^= sndRng_ >> 17;
        sndRng_ ^= sndRng_ << 5;
        return sndRng_;
    }

    void queueWorldSound(const std::string &name,
                         const float pos[3],
                         float vol,
                         float attn,
                         float pitch,
                         bool local) {
        if (worldSounds_.size() < 96) {
            worldSounds_.push_back({name, {pos[0], pos[1], pos[2]}, vol, attn, pitch, local});
        }
    }

    void queuePmSounds(PmGlue &pm, const float pos[3], bool local) {
        for (const PmGlue::Sound &s : pm.takeSounds()) {
            queueWorldSound(s.name, pos, s.volume, s.attenuation, float(s.pitch) / 100.f, local);
        }
    }

    void queueShotSound(cs::Id id, bool silenced, const float pos[3]) {
        if (shotSounds_.size() < 64) {
            shotSounds_.push_back({id, silenced, {pos[0], pos[1], pos[2]}});
        }
    }

    void layDownRemote(bot::Bot &b);
    void remoteFootsteps(bot::Bot &b, float dt);
    void botGrenades(bot::Bot &b);
    void botLoot(bot::Bot &b);
    void resolveShot(int shooter, const cs::ShotEvent &s);
    void respawnBot(bot::Bot &b);
    void respawnPlayer(bool bonus = true);
    float joinWait_ = 0.f;
    void bots_afterTick(float dt);
    static int hitgroupAt(float zFrac);
    void addImpactDecal(const cs::Vec3 &from, const cs::Vec3 &to, const cs::TraceHit &hit);

    struct Bleed {
        bool valid = false;
        cs::Vec3 pos{}, dir{};
    } bleed_;

    void bleedOntoWorld(const cs::Vec3 &at, const cs::Vec3 &dir, float dmg);
    void pushBloodDecal(const float pos[3], const float n[3]);

    void loadHitboxes(const std::string &assets);

    struct DrawXf {
        float pos[3];
        float yaw;
    };

    std::map<int, DrawXf> actorXf_;
    std::map<int, std::vector<mdl::Mat34>> actorPose_;
    int actorHitboxes(
        const ActorBox &ab, const float s[3], const float e[3], float &t, int &group) const;
    mdl::Model hbModel_;
    std::vector<mdl::Mat34> hbStand_, hbDuck_;
    bool hbReady_ = false;
    void pushDecal(const float pos[3], const float n[3], bool puff);
    bool addExitDecal(const cs::Vec3 &from, const cs::Vec3 &to, const cs::TraceHit &hit);
    void
    addPenetrationExit(const cs::Vec3 &entry, const cs::Vec3 &entryNormal, const cs::Vec3 &resume);
    std::vector<decal::Instance> decals_;
    std::vector<puff::Instance> puffs_;
    nade::World nades_;
    nade::Smoke smoke_;
    std::vector<WeaponDrop> nadeBodies_;
    double flashHold_ = 0, flashEnd_ = 0;
    uint32_t nadeRng_ = 0x9E3779B9u;
    float blastPos_[3] = {0, 0, 0};
    double blastAt_ = -100;
    void throwNades(const cs::Events &ev);
    void explodeNade(const nade::Blast &b);
    bool nadeLos(const float a[3], const float b[3]) const;
    void nadePuff(const float pos[3],
                  const float vel[3],
                  float scale,
                  float life,
                  bool dark = false,
                  int fire = 0,
                  float delay = 0.f);
    void clearNades();
    uint32_t decalRng_ = 0xDECA15u;
    bool findSpawn(bool ct, float origin[3], float &yaw, int skipActor);
    void syncActors();
    void separateActors(float dt);
    bot::Manager bots_;
    nav::Graph nav_;
    PmWorld world_;
    map::Map map_;
    bool hasMap_ = false;
    int spawnIdx_[2] = {0, 0};
    float spawnYaw_ = 0;
    bool spawnYawPending_ = false;
    PmGlue pm_;
    PlayerState player_;
    int health_ = 100;
    std::vector<Target> targets_;
    cs::Arsenal arsenal_;
    cs::Events pending_;
    brass::Sim brass_;
    std::vector<ShotLog> shotLog_;
    eco::Economy eco_;
    bool ct_ = false;
    int playerModel_ = -1;
    float buyTimeLeft_ = eco::kBuyTime;
    eco::Result lastBuy_ = eco::Result::Ok;
    unsigned buySerial_ = 0;
    Loadout lastLoadout_, favorite_;
    bool autoBuy_ = false, loadoutDirty_ = false;
    Loadout snapshotLoadout() const;
    eco::Result buyLoadout(const Loadout &l);
    bool doBuy(const std::string &cmd);
    void doBotCommand(const std::string &cmd);

    bool active_ = false;
    gm::Config cfg_;
    gm::Phase phase_ = gm::Phase::Live;
    float phaseT_ = 0;
    int round_ = 0, wins_[2] = {0, 0};
    std::string banner_;
    int botSkill_ = 1;
    bool noBots_ = false;

    int members(bool ct) const {
        return bots_.count(ct) + (ct_ == ct ? 1 : 0);
    }

    bool classic() const {
        return active_ && cfg_.mode == gm::Mode::Classic;
    }

    int vipId_ = -1, lmsAlivePrev_ = 0;
    void pickVip();
    bool actorAlive(int actorId) const;
    void syncTeamScore();

    void lmsFinish(const std::string &text) {
        endMatch(text);
    }

    void modeTick(float dt);
    void beginRound();
    void finishRound(int winner);
    void endMatch(const std::string &text);
    bool pickDmSpawn(int skipActor, float o[3], float &yaw);
    void placePlayerAt(const float o[3], float yaw);
    void giveDefaultPistol();
    double time_ = 0, playerShotAt_ = -100;
    double radioAt_[2] = {-100, -100};
    float eyeOffset_ = 0, eyeStart_ = 0, eyeT_ = 0, lastEyeZ_ = 0;
    bool wasDucking_ = false;
};
