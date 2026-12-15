#pragma once
// CS bots. Phase 1: entities; phase 2: navigation; phase 3: sight, aiming, real weapons, damage, death / respawn, buying.
// (original header follows) CS bots, phase 1: entities. A bot is a second player: its own pm_shared state (PmGlue), a hull the player and the other bots
// collide with, a name, a team, a skill and a model. Phase 1 bots stand where they spawn; phase 2 adds navigation inside
// Bot::think(), phase 3 combat.
//
// Ported from BOT LOGIC (botmanager.cpp): the five skill rows (CBotManager::InitSkillData values), skill names / parsing,
// name picking, add / kick by name / kick last / kick all. Everything tied to the old engine (cube grid map, waypoint
// files, pickups) is not used: this engine has a triangle map and no .wpt files.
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
#include "game/economy.h"
#include "platform/input.h"
namespace nade { struct Smoke; }

namespace bot {

// ---- skill ------------------------------------------------------------------------------------------------------------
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
constexpr int kNumSkills = 6;                     // 0 best .. 4 bad, 5 expert (sharper than best)
constexpr int kSkillMixed = kNumSkills;           // not a skill row: "every bot gets a random skill" (Manager::setSkill / add)
const Skill& skill(int nr);
const char* skillName(int nr);                    // "best" .. "expert"; kSkillMixed -> "mixed"
int parseSkill(const std::string& s);             // "best|good|medium|worse|bad|expert|mixed" or "1".."6" -> 0..5 (mixed -> kSkillMixed), else -1

// What a bot can perceive of another fighter (the player or another bot); built by the Manager / Game every tick.
struct Contact { int id; bool ct; float pos[3]; float vel[3]; bool ducking; bool alive; bool fired = false; };   // fired: pulled the trigger in the last quarter second (gunfire carries)
inline float contactEyeZ(const Contact& c) { return c.pos[2] + (c.ducking ? 12.f : 17.f); }

// Where a team last saw an enemy (any member's sighting): teammates without a target go and look there.
struct Intel { float pos[3] = {0, 0, 0}; double at = -100; int spotter = -1; };

constexpr int kMaxBots = 24;
constexpr int kMaxNameLen = 15;

// ---- one bot ----------------------------------------------------------------------------------------------------------
class Bot {
public:
    float speedScale = 1.f;   // run speed multiplier (the player's teammates are slowed down)
    int id = 0;                                   // actor id (>= 1); the human player is kActorPlayer (0)
    std::string name = "Bot";
    bool ct = false;
    int skill = 1;
    int model = 0;                                // player model: 0..3 T, 4..7 CT (render/player_view.h)
    std::string weapon = "knife";                 // what the third-person model holds
    bool alive = true;
    bool remote = false;                          // a human on another device: no brain, no movement here; the net layer feeds setRemoteState()
    // ---- combat (phase 3) ----
    int health = 100, kills = 0, deaths = 0;
    double diedAt = 0;
    cs::Arsenal arsenal;                          // the same weapon state machine the player uses
    eco::Economy eco;                             // own money: kill rewards, buying at (re)spawn
    int enemyId = -1;                             // current target (-1 none)
    bool ffa = false;                             // free for all (deathmatch): everybody else is an enemy, whatever their side
    bool hostile(const Contact& c) const { return c.id != id && c.alive && (ffa || c.ct != ct); }
    int shotsFired = 0;
    struct NetVitals { int health = 100, armor = 0, clip = 0, reserve = 0, fov = 90; bool helmet = false, noAmmo = false, reloading = false; } net;   // remote players only: what his own device reports (HUD / scope / reload when you watch him)
    // ---- grenades: carried counts; think() asks for a throw, the Game works out the arc (and whether it is safe) ----
    int heNades = 0, flashNades = 0, smokeNades = 0;
    cs::Id wantNade = cs::Id::None; float nadeTarget[3] = {0, 0, 0};
    void buyNades();
    // ---- loot: the Game points at a better gun lying nearby ----
    bool hasLoot = false; float loot[3] = {0, 0, 0};
    double blindUntil = 0;                        // flashbang: no target acquisition before this game time
    const nade::Smoke* smoke = nullptr;           // set by Game: thick smoke between the bot and a target blocks its sight

    float origin[3] = {0, 0, 0}, velocity[3] = {0, 0, 0};   // hull centre, like the player's
    float prevOrigin[3] = {0, 0, 0}, prevYaw = 0;          // state one tick ago: the renderer blends prev -> current by the leftover frame time
    float yaw = 0, pitch = 0;
    bool onGround = false, ducking = false;
    // Remote players only: footstep timing (their pm_shared runs on their own device, so Game synthesizes the sounds).
    float stepTimer = 0, airFallSpeed = 0; bool stepWasGround = true, stepLeft = false;

    Bot();
    ~Bot();
    Bot(const Bot&) = delete;
    Bot& operator=(const Bot&) = delete;

    void init(PmWorld* world, int id, bool ct, int skill, const std::string& name, int model, const std::string& weapon);
    void spawn(const float origin[3], float yaw);
    void setRemoteState(const float o[3], const float v[3], float yaw_, float pitch_, bool duck, bool ground, const std::string& weaponName);
    UserCmd think(float dt, double now, const std::vector<Contact>& others);                      // the brain: phase 2 = wander along nav paths between random goals; without a nav graph: stand still
    void setNav(const nav::Graph* g, bool wander) {
        if (g != nav_ || own_.size() != (g ? g->count() : 0)) own_.reset(g ? g->count() : 0);
        nav_ = g; wander_ = wander; if (!g || !wander) { path_.clear(); } sleeping_ = false; }
    void setKnowledge(nav::Knowledge* k) { know_ = k; }
    // Where each side starts (spawn centroids): rushers push toward the enemy base, defenders hold cover spots near their own.
    void setBases(const float own[3], const float enemy[3]) { for (int k = 0; k < 3; ++k) { ownBase_[k] = own[k]; enemyBase_[k] = enemy[k]; } hasBase_ = true; }
    void setIntel(Intel* i) { intel_ = i; }                   // the team's shared last-seen-enemy report (null = none, e.g. free for all)       // the team's shared discovered-waypoint set (null = this bot keeps its own)
    void holdPosition(double until) { holdUntil_ = until; holdYaw_ = yaw; spotGoal_ = false; }   // stand still (e.g. while its own grenade is in the air)
    int pathLeft() const { return int(path_.size()) - int(pathIdx_); }
    float stuckAt[3] = {0, 0, 0}, stuckTgt[3] = {0, 0, 0}, stuckPrev[3] = {0, 0, 0}; uint8_t stuckFlags = 0;   // where / on what kind of edge the last stuck event happened
    int goalsReached = 0, repaths = 0, stuckEvents = 0;   // counters for tests / debugging
    void step(float dt, double now, const std::vector<Contact>& others);   // think + weapon logic + one PM_Move (skipped while at rest)
    void respawn(const float origin[3], float yaw);   // full health, fresh gear (knife + pistol, then buy with the money it has)
    bool knivesOnly = false;                       // bot_knives_only: no guns, ever
    // VIP mode (set by the Game every round): the VIP stays near his own base, his guards walk to him, the hunters walk to him to kill him.
    int vipTarget = -1;                            // actor id of the VIP to hunt / guard (-1 = none, or this bot is the VIP)
    bool vipGuard = false, vipSelf = false;        // guard (CT) / this bot is the VIP
    void makeVip();                                // pistol only, full armor, no grenades
    bool followHuman = true;                       // bot_follow: teammates stick with the human player (not in free for all)
    void giveLoadout(cs::Id primary);              // free round-one gear: knife, team pistol, a primary
    void buyGear();                                // spend money like a CS bot: best affordable primary, then armor
    // Applies damage (hitgroup / armor already considered by the caller's multiplier). Returns true if this killed the bot.
    bool takeDamage(float dmg, int hitgroup, double now);
    // Somebody shot this bot from `from`: it turns to face the shooter and goes after him (CS bots always react to damage).
    void hurtBy(const float from[3], double now) { for (int k = 0; k < 3; ++k) hurtFrom_[k] = from[k]; hurtAt_ = now; }
    void cheerKill(double now) { say(now, "Enemy down.", 4.0); }   // radio call after a kill
    void knock(const float dv[3]) { if (pm_ && alive && !remote) { pm_->addVelocity(dv); sleeping_ = false; } }   // blast knockback (a remote player's own client pushes him)
    std::vector<PmGlue::Sound> takeSounds() { return pm_ ? pm_->takeSounds() : std::vector<PmGlue::Sound>(); }   // footsteps / jumps / landings from its own PM_Move
    std::vector<cs::ShotEvent>& shots() { return ev_.shots; }   // trigger pulls this tick; the Game resolves them (traces + damage) and clears
    bool firedRecently(double now) const { return now - lastFire_ < 0.25; }
    bool reloadingNow() const { return remote ? net.reloading : arsenal.reloading(); }
    std::vector<std::string> takeRadio() { std::vector<std::string> r; r.swap(radio_); return r; }   // radio calls said since the last call ("Fire in the hole!" ...)
    void setCombat(bool on) { combat_ = on; }
    void setPhysinfo(const char* k, const char* v) { if (pm_) pm_->setPhysinfo(k, v); }   // same movement rules as the player (slj ...)
    void setAutoBhop(bool on) { if (pm_) pm_->setAutoBhop(on); }
    void nudge(const PmWorld& w, float dx, float dy);   // soft push from overlapping bodies: moves the origin horizontally, stopping at walls
    Box hull() const;                             // movement hull as an AABB at the current origin
    float speed2D() const;
    float eyeHeight() const;
private:
    std::unique_ptr<PmGlue> pm_;
    bool sleeping_ = false;
    // navigation (phase 2)
    const nav::Graph* nav_ = nullptr; bool wander_ = true; PmWorld* world_ = nullptr;
    nav::Knowledge own_, *know_ = nullptr; double discoverAt_ = 0, followAt_ = 0; std::vector<int> nearTmp_;   // discovered waypoints (shared with the team unless free for all)
    Intel* intel_ = nullptr; double chasedIntel_ = -100;
    nav::Knowledge& kn() { return know_ ? *know_ : own_; }
    std::vector<int> path_; std::vector<uint8_t> pathFlags_; size_t pathIdx_ = 0;   // pathFlags_[i] = flags of the edge into path_[i]
    float retryT_ = 0, stuckT_ = 0, lastX_ = 0, lastY_ = 0, jumpCool_ = 0; int stuck_ = 0;
    uint32_t rng_ = 1;
    uint32_t rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
    bool newGoal();
    const std::vector<Contact>* others_ = nullptr; double now_ = 0, spawnT_ = -1;   // set every think(): used by newGoal() to hunt / follow the player / spread out
    bool spotGoal_ = false; double holdUntil_ = 0, nadeAt_ = 0, lootAt_ = 0; float holdYaw_ = 0;
    bool newGoalTo(int node);
    // combat
    bool combat_ = true;
    cs::Events ev_;
    double lastFire_ = -10, searchAt_ = 0, shootAt_ = 0, lastSeenT_ = -100, burstUntil_ = 0, pauseUntil_ = 0, strafeUntil_ = 0, noiseUntil_ = 0, weaponCheckAt_ = 0;
    float lastSeen_[3] = {0, 0, 0}, noise_[3] = {0, 0, 0}, strafeDir_ = 1.f; bool chasing_ = false; uint32_t tick_ = 0;
    // CS 1.6 style aim (spring-damper view, head / body choice, eased random offset)
    struct Hist { double t; float p[3]; }; static constexpr int kHist = 16; Hist hist_[kHist]; int histHead_ = 0, histN_ = 0, histEnemy_ = -1;   // recent enemy positions (reaction time)
    float lookYawVel_ = 0, lookPitchVel_ = 0, aimOff_[3] = {0, 0, 0}, aimOffGoal_[3] = {0, 0, 0}; double aimOffAt_ = 0, aimRollAt_ = 0; bool aimHead_ = false;
    // CS 1.6 behaviours: radio, camping, crouch-shooting, scoping, retreating
    std::vector<std::string> radio_; double radioAt_ = -100, zoomAt_ = 0, duckRollAt_ = 0, retreatUntil_ = 0;
    bool camper_ = false, duckShoot_ = false;
    float hurtFrom_[3] = {0, 0, 0}; double hurtAt_ = -100;   // last shooter's position / time (hurtBy)
    // roles and hearing
    bool rusher_ = false, hasBase_ = false; float ownBase_[3] = {0, 0, 0}, enemyBase_[3] = {0, 0, 0}; double hearAt_ = 0;
    bool sniperRifle() const;
    bool listen(double now, const std::vector<Contact>& others);
    void say(double now, const char* text, double cooldown = 5.0);
    const Contact* findEnemy(double now, const std::vector<Contact>& others);
    bool inFov(const float p[3]) const;
    bool visible(const float eye[3], const float to[3]) const;
    void eyePos(float e[3]) const;
    void manageWeapon(double now, bool enemyVisible, UserCmd& c);
};

// ---- the set of bots --------------------------------------------------------------------------------------------------
// Finds a free spot for a new bot of one side: fills origin / yaw, false = none (the manager then does not add the bot).
using SpawnPicker = std::function<bool(bool ct, float origin[3], float& yaw)>;

class Manager {
public:
    Bot* add(PmWorld& world, const SpawnPicker& pick, bool ct, int skill = -1, const std::string& name = std::string());
    bool kickByName(const std::string& name, std::string& kicked);
    bool kickLast(std::string& kicked);
    void kickAll(bool keepRemote = false);         // keepRemote: only the computer bots leave, humans stay
    bool kickById(int id);
    void setSkill(int skill, Bot* only = nullptr);   // one bot, or every bot plus the default for new ones; kSkillMixed = a random skill per bot
    int defaultSkill() const { return defaultSkill_; }
    void setReservedModel(int m) { reservedModel_ = m; }                                    // the player's model (0..7, -1 = none): new bots avoid it
    void setStartMoney(int m) { startMoney_ = m; }                                          // mp_startmoney for bots added from now on
    // Movement rules shared with the human player: applied to every bot now and to bots added later.
    void setPhysinfo(const char* k, const char* v) { physinfo_[k] = v; for (auto& b : bots_) b->setPhysinfo(k, v); }
    void setAutoBhop(bool on) { autoBhop_ = on; for (auto& b : bots_) b->setAutoBhop(on); }
    // Spawn centroids of the two sides, from the map (T first). Bots added later get them too.
    void setBases(const float t[3], const float ct[3]) { for (int k = 0; k < 3; ++k) { base_[0][k] = t[k]; base_[1][k] = ct[k]; } haveBase_ = true; for (auto& b : bots_) applyBases(*b); }
    void setFollowHuman(bool on) { follow_ = on; for (auto& b : bots_) b->followHuman = on; }   // bot_follow
    void setKnivesOnly(bool on) { knives_ = on; for (auto& b : bots_) b->knivesOnly = on; }   // bot_knives_only
    // Loads bot names from a botm.cfg text (one per line, '#' comments, max kMaxNameLen chars). Returns how many were loaded;
    // 0 keeps the built-in fallback list.
    // Sections: [CT] / [T] = per-team lists; names before any header go to both teams.
    int loadNames(const std::string& text);

    const std::vector<std::unique_ptr<Bot>>& bots() const { return bots_; }
    int count() const { return int(bots_.size()); }
    int count(bool ct) const;
    Bot* byId(int id);
    const Bot* byId(int id) const;
    Bot* byName(const std::string& name);

    void tick(PmWorld& world, float dt, double now, const std::vector<Contact>& extra);   // every bot thinks + moves; `extra` = fighters that are not bots (the player)
    void setCombat(bool on) { combat_ = on; for (auto& b : bots_) b->setCombat(on); }
    void setFreeForAll(bool on) { ffa_ = on; for (auto& b : bots_) b->ffa = on; }
    void appendBoxes(std::vector<ActorBox>& out) const;   // one ActorBox per bot, in bot order
    void seed(uint32_t s) { rng_ = s ? s : 1; }
    void setNav(const nav::Graph* g) { nav_ = g; know_[0].reset(g ? g->count() : 0); know_[1].reset(g ? g->count() : 0); for (auto& b : bots_) b->setNav(g, wander_); }
    float discovered(bool ct) const { return know_[ct ? 1 : 0].fraction(); }    // share of the map's waypoints this team has found
    void setWander(bool on) { wander_ = on; for (auto& b : bots_) b->setNav(nav_, on); }   // false: bots stand still
private:
    const nav::Graph* nav_ = nullptr; bool wander_ = true, combat_ = true, ffa_ = false;
    Intel intel_[2];                               // [0] = T, [1] = CT
    nav::Knowledge know_[2];                       // [0] = T, [1] = CT: waypoints found by anybody on that team
    std::vector<std::unique_ptr<Bot>> bots_;
    int nextId_ = 1;
    int defaultSkill_ = 1;                          // a skill row, or kSkillMixed
    int pickSkill() { return defaultSkill_ == kSkillMixed ? int(rnd() % unsigned(kNumSkills)) : defaultSkill_; }
    int startMoney_ = 800; bool knives_ = false; bool follow_ = true; bool autoBhop_ = false; std::map<std::string, std::string> physinfo_; int reservedModel_ = -1;
    uint32_t rng_ = 0xB0757u;
    uint32_t rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
    std::string pickName(bool ct);
    float base_[2][3] = {{0, 0, 0}, {0, 0, 0}}; bool haveBase_ = false;      // [0] = T, [1] = CT
    void applyBases(Bot& b) const { if (haveBase_) b.setBases(base_[b.ct ? 1 : 0], base_[b.ct ? 0 : 1]); }
    std::vector<std::string> namesCT_, namesT_;   // from botm.cfg; empty = built-in kNames
};

}  // namespace bot
