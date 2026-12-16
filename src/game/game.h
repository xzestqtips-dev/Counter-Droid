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

// What happened to a bullet that left a gun (for debug drawing / future decals + damage).
struct ShotLog { cs::Id weapon; cs::Vec3 from, to; int penetrations = 0; };

// A killable stand-in player. pos = hull centre.
struct Target { float pos[3]; float yaw; bool ct; int health = 100; float dead = 0; };

class Game {
public:
    // assets: asset root ("" on Android). Loads maps/<mapName>.glb if present, else the box test level.
    // debugLoadout: start with knife + USP + AK-47 (the old test loadout, used by the self-tests). false = real start: knife + team pistol,
    // $800, everything else comes from the buy menu.
    void init(const std::string& assets = "", const std::string& mapName = "de_dust2", bool debugLoadout = true);
    const map::Map* map() const { return hasMap_ ? &map_ : nullptr; }
    // Camera view offset: pm_shared's value plus a short visual ease after standing up (kStandEase seconds).
    // Shots and collision keep using the real, unsmoothed eye (pm_.viewHeight()).
    float viewHeight() const { return pm_.viewHeight() + eyeOffset_; }
    int waterLevel() const { return pm_.waterLevel(); }                    // 0 dry .. 3 eyes under water (map "water" volumes)
    static constexpr float kStandEase = 0.1f;
    void respawn(bool ct);
    bool takeSpawnYaw(float& yaw) { if (!spawnYawPending_) return false; spawnYawPending_ = false; yaw = spawnYaw_; return true; }                     // move to the next spawn of that team (map spawns, else the origin)
    void tick(const UserCmd& cmd, float dt);   // fixed timestep; runs PM_Move, then the weapon logic
    void onCommand(const std::string& cmd);    // one-shot UI commands: slot1-3, nade_*, "give <weapon>", "weapon <name>", buy, pickup
    const PlayerState& player() const { return player_; }
    const PmWorld& world() const { return world_; }
    void debugSetOrigin(float x, float y, float z) { pm_.setOrigin(x, y, z); tick(UserCmd{}, 0.0f); }

    // ---- economy / buying ----
    const eco::Economy& economy() const { return eco_; }
    eco::Economy& economy() { return eco_; }
    int health() const { return health_; }
    void setTargets(std::vector<Target> t) { targets_ = std::move(t); }
    const std::vector<Target>& targets() const { return targets_; }
    void damageTarget(int i, int dmg, bool reward = true);   // +$500 for killing an enemy, -$500 for a teammate (reward: only when the player did it)
    void hurt(int dmg, bool useArmor);         // death respawns with full health and the default loadout
    int money() const { return eco_.money(); }
    eco::Team team() const { return ct_ ? eco::Team::CT : eco::Team::T; }
    bool isCT() const { return ct_; }
    float buyTimeLeft() const { return buyTimeLeft_; }
    bool inBuyZone() const;                                    // standing in your own base (around your team's spawns)
    bool canShop() const { return !dead_ && buyTimeLeft_ > 0.f && inBuyZone() && !youAreVip(); }   // the VIP has to make do with his pistol
    bool weaponInReach() const;                                // a dropped weapon the pickup button could take
    eco::Result lastBuyResult() const { return lastBuy_; }
    unsigned buySerial() const { return buySerial_; }          // bumps on every buy attempt (the UI shows a toast when it changes)
    void newGame(bool ct, int bots = 0, int botSkill = 1);     // fresh start: $800, knife + team pistol, new round, respawn; `bots` split over both sides
    void newRound();                                           // refills the buy timer (call at round start)
    void killedWith(cs::Id weapon) { eco_.onKill(weapon); }   // hook for the damage code once victims exist
    int endRound(bool won, bool bombWin = false) { return eco_.onRoundEnd(won, bombWin); }

    // ---- loadouts: rebuy / autobuy / favorite ----
    // "rebuy"       buys what you carried when you last died / when the last round ended (whatever you do not own now and can pay for).
    // "autobuy"     buys your saved favorite loadout; "savebuy" saves what you carry now as that favorite; "autobuy_toggle" turns the automatic
    //               autobuy at the start of every Classic round on / off. Both loadouts persist (Engine writes loadout.cfg when takeLoadoutDirty()).
    struct Loadout {
        cs::Id primary = cs::Id::None, pistol = cs::Id::None;
        int he = 0, flash = 0, smoke = 0;
        bool vest = false, helm = false, defuser = false, nvgs = false, valid = false;
    };
    const Loadout& lastLoadout() const { return lastLoadout_; }
    const Loadout& favoriteLoadout() const { return favorite_; }
    bool autoBuyEnabled() const { return autoBuy_; }
    std::string loadoutText() const;                       // the loadout.cfg contents
    void setLoadoutText(const std::string& text);          // restore from loadout.cfg (unknown lines are ignored)
    bool takeLoadoutDirty() { const bool d = loadoutDirty_; loadoutDirty_ = false; return d; }
    static std::string describeLoadout(const Loadout& l);  // "AK-47 + USP, vest + helmet, 2 grenades" for the menu

    // ---- game modes (see game/gamemode.h) ----
    // startMatch() replaces newGame(): it builds the teams (Classic: you + perTeam-1 mates vs perTeam enemies; Deathmatch: dmPlayers-1 rivals)
    // and starts round 1 / the free for all. newGame() leaves modes off (the old practice setup: no rounds, death = respawn after 3 s).
    void startMatch(const gm::Config& cfg, bool ct, int botSkill = 1);
    bool modeActive() const { return active_; }
    const gm::Config& modeConfig() const { return cfg_; }
    bool freeForAll() const { return active_ && gm::isFfa(cfg_.mode); }                                  // Deathmatch / Last Man Standing: no sides
    bool roundBased() const { return active_ && gm::roundBased(cfg_.mode); }                             // Classic / VIP / Last Man Standing: freeze time, one life per round
    bool vipMode() const { return active_ && cfg_.mode == gm::Mode::Vip; }
    int vipId() const { return vipId_; }                                                                 // actor id of this round's VIP (kActorPlayer = you), -1 none
    bool youAreVip() const { return vipMode() && vipId_ == 0; }
    std::string vipName() const;                                                                         // "" when there is no VIP
    int lmsAlive() const;                                                                                // Last Man Standing: how many are still alive
    gm::Phase phase() const { return phase_; }
    float phaseTimeLeft() const { return phaseT_ > 0.f ? phaseT_ : 0.f; }     // Freeze / Live / RoundEnd / MatchEnd countdown; Deathmatch: match time left
    int roundNumber() const { return round_; }
    int teamWins(bool ct) const { return wins_[ct ? 1 : 0]; }
    int aliveCount(bool ct) const;                                              // Classic: living players of a side, you included
    int aliveHealth(bool ct) const;                                             // Classic: total health of the living players of a side
    bool canNewRound() const { return active_ && cfg_.mode == gm::Mode::Classic && dead_ && phase_ == gm::Phase::Live && netRole_ == 0 && !noBots_; }
    bool newRoundNow();                                                         // dead and tired of waiting: replay this round right away (no win, no bonus)
    const std::string& banner() const { return banner_; }                       // "Terrorists win the round" ..., empty when there is nothing to announce
    struct Standing { std::string name; int kills, deaths; bool you, ct; bool alive = true, bot = true; };   // bot: a computer player (false = you and humans on other devices)
    std::vector<Standing> standings() const;                                    // everybody, best score first
    // Final result of a Classic match (valid while phase() == MatchEnd): winner -1 = draw / 0 = T / 1 = CT, round wins, the full table (best first),
    // MVP = best player (kills, then fewer deaths) of the winning team (of everybody on a draw), mostKills = best player overall (indices into table).
    struct MatchSummary { int winner = -1, wins[2] = {0, 0}, mvp = -1, mostKills = -1; std::vector<Standing> table; };
    MatchSummary matchSummary() const;
    bool inputLocked() const { return active_ && (phase_ == gm::Phase::Freeze || phase_ == gm::Phase::MatchEnd); }

    // ---- bots ----
    // Console: bot_add [t|ct] [skill], bot_kick [name], bot_kickall, bot_skill <best|good|medium|worse|bad|expert|mixed|1-6> [name]. Without a side bot_add
    // picks the enemy team. Bots spawn on free spots around the map's spawn points.
    void setPlayerModel(int m) { playerModel_ = m; bots_.setReservedModel(m); }   // 0..3 T, 4..7 CT: bots avoid it, the corpse wears it
    int playerModel() const { return playerModel_; }
    bot::Bot* addBot(bool ct, int skill = -1, const std::string& name = std::string());   // returns nullptr while setNoBots(true)
    // ---- multiplayer ----
    // setNoBots(true): no computer players at all (startMatch / bot_add add none) - set it when a LAN session is running.
    // Humans on other devices are "remote" actors: they use the bot slots (hull, hitboxes, model, score, kill feed, respawn) but are never
    // thinking or moving here; the net layer reports their state with setRemoteState(). The round / time limit waits until both sides have somebody.
    void setNoBots(bool on) { noBots_ = on; }
    bool noBots() const { return noBots_; }
    bot::Bot* addRemote(bool ct, const std::string& name, int model);       // id of the new actor = ->id
    // alive = what the owner's own report says: a report of "dead" lays the actor down (a death by falling, or a kill message that got lost),
    // a report of "alive" after the corpse has lain for a moment stands it up at the reported spot again (its respawn).
    void setRemoteState(int id, const float origin[3], const float vel[3], float yaw, float pitch, bool ducking, bool onGround, const std::string& weapon, bool alive = true);
    void removeRemote(int id);
    void removeAllRemotes() { bots_.kickAll(false); syncActors(); }          // the LAN session ended: every human on another device is gone
    // ---- multiplayer combat (phase 4) ----
    // You resolve your own bullets: a hit on a remote actor is not applied here, it is queued (takeNetHits) for the net layer, which sends it to the
    // victim. The victim runs netHitMe() with the attacker's actor id; if that kills him he announces it and everybody calls netKill().
    // Your own trigger pulls are queued too (takeNetShots) so the others see the animation and the bullet hole.
    struct NetHit { int victim; float dmg; int hitgroup; cs::Id weapon; };
    struct NetShot { cs::Id weapon; float o[3], f[3]; };
    void setNetOut(bool on) { netOut_ = on; if (!on) { netHits_.clear(); netShots_.clear(); netNades_.clear(); } }
    std::vector<NetHit> takeNetHits() { std::vector<NetHit> v; v.swap(netHits_); return v; }
    std::vector<NetShot> takeNetShots() { std::vector<NetShot> v; v.swap(netShots_); return v; }
    // Trigger pulls of bots and remote players this frame (where the muzzle was): the engine turns them into 3D gunfire sounds.
    struct ShotSound { cs::Id id; bool silenced; float pos[3]; };
    // Everything else that makes noise in the world (footsteps, jumps, hits, pain, death, ricochets). local = the player's own: heard from inside, not 3D.
    struct WorldSound { std::string name; float pos[3]; float volume, attenuation, pitch; bool local; };
    std::vector<WorldSound> takeWorldSounds() { std::vector<WorldSound> v; v.swap(worldSounds_); return v; }
    std::vector<ShotSound> takeShotSounds() { std::vector<ShotSound> v; v.swap(shotSounds_); return v; }
    bool netHitMe(int attackerActor, float dmg, int hitgroup, cs::Id weapon);                   // damage that another player's client says he did to you
    // killerActor: actor id of the killer (kActorPlayer = you, -1 = nobody); victimActor: a remote actor. Credits the kill, shows it in the chat / feed.
    void netKill(int killerActor, int victimActor, cs::Id weapon, bool headshot);
    // ---- multiplayer rounds / drops (phase 5) ----
    // Host (role 1): runs the rules (round end, next round, match end) and queues a NetRound at every phase change and about once a second.
    // Client (role 2): never decides anything, it applies netRoundIn(); startMatch() is called with the host's rules.
    struct NetRound { int phase, winner; bool clock; int round, wins[2]; float phaseT; std::string banner; };
    struct NetDrop { bool taken; unsigned uid; cs::Id id; int clip, reserve; float pos[3], vel[3], yaw; };
    void setNetRole(int r) { netRole_ = r; }
    void setNetId(int id) { netId_ = id; }
    unsigned matchSerial() const { return matchSerial_; }                                       // bumps whenever a match (re)starts: the host sends its rules again
    std::vector<NetRound> takeNetRound() { std::vector<NetRound> v; v.swap(netRounds_); return v; }
    std::vector<NetDrop> takeNetDrops() { std::vector<NetDrop> v; v.swap(netDrops_); return v; }
    void netRoundIn(const NetRound& n);
    void netDropCreate(unsigned uid, cs::Id id, int clip, int reserve, const float pos[3], const float vel[3], float yaw);
    void netDropTaken(unsigned uid);
    // ---- multiplayer grenades (phase 6) ----
    // You simulate your own grenades and announce each throw (takeNetNades) and where it went off; everybody else flies a copy ("mirror") that only goes off when
    // that message arrives. Every device then runs the effects and applies the blast to its OWN player (the victim applies damage, like bullets): remote actors are
    // skipped in the blast, so nobody is hurt twice. `delaySec` = how long ago it was sent (the copy is fast-forwarded by that much).
    struct NetNade { bool boom; cs::Id id; unsigned uid; float pos[3], fwd[3]; float age; bool drop; };   // boom = went off at pos; else thrown from pos along fwd, pin out for `age` s
    std::vector<NetNade> takeNetNades() { std::vector<NetNade> v; v.swap(netNades_); return v; }
    void netNadeIn(int actor, const NetNade& n, float delaySec);
    void switchTeam(bool ct);                                                                   // mid-match team change: you play the other side from the next round (Deathmatch: now)
    void remoteShot(int actor, cs::Id weapon, const float origin[3], const float fwd[3]);        // another player fired: animation + bullet hole
    const std::vector<std::unique_ptr<bot::Bot>>& bots() const { return bots_.bots(); }
    bot::Manager& botManager() { return bots_; }
    const nav::Graph& nav() const { return nav_; }

    // ---- combat (phase 3) ----
    // Bullets (player and bots) hit players / bots through traceRay(); damage follows CS: hit-group multiplier, armor, friendly fire off.
    // There are no rounds yet, so death is deathmatch style: bots and the player respawn kRespawnDelay seconds later with the round-loss bonus.
    static constexpr float kRespawnDelay = 3.f;
    static constexpr int kTargetBase = 1000;                      // trace entity ids >= this are stand-in targets (index = id - kTargetBase)
    int armor() const { return eco_.armor(); }
    unsigned painSerial() const { return painSerial_; }          // bumps whenever a bullet hurts the player
    const float* painFrom() const { return painFrom_; }          // x, y of the last attacker
    bool dead() const { return dead_; }
    // Joining a LAN game: watch for `sec` seconds, then spawn (0 = cancel). joinWait() = seconds left.
    void spectateFor(float sec) { joinWait_ = sec; if (sec > 0.f) { dead_ = true; health_ = 0; diedAt_ = time_; killedBy_.valid = false; killerId_ = 0; } }
    float joinWait() const { return joinWait_; }
    // Loads maps/<name>.glb (or the box level if missing), drops the bots / nav / effects of the old map. Call startMatch() afterwards.
    bool changeMap(const std::string& assets, const std::string& mapName);
    // Kill cam info: who killed you and how (valid until you respawn). The engine shows it while the death camera runs.
    struct KilledBy { bool valid = false; std::string name; cs::Id weapon = cs::Id::None; bool headshot = false; int distance = 0; };   // distance in metres (units / 52.5)
    const KilledBy& killedBy() const { return killedBy_; }
    int killerId() const { return killerId_; }                    // actor id that killed the player (0 = yourself / unknown)
    float deadFor() const { return dead_ ? float(time_ - diedAt_) : 0.f; }
    const bot::Bot* killerBot() const { return killerId_ > 0 ? bots_.byId(killerId_) : nullptr; }
    void clipCamera(const float from[3], float to[3]) const;      // pulls `to` back so the camera does not end up inside a wall
    void setPlayerName(const std::string& n) { playerName_ = n.empty() ? std::string("You") : n; }   // shown on the scoreboard (multiplayer name)
    int kills() const { return kills_; }
    int deaths() const { return deaths_; }
    struct KillEvent { std::string killer, victim, weapon; bool headshot, killerCt, victimCt, killerYou, victimYou; };   // for the chat (real player name, not "You")
    struct DmgDealt { int dmg; bool headshot; };                                              // damage you dealt to someone else (for the crosshair indicator)
    std::vector<DmgDealt> takeDmgDealt() { std::vector<DmgDealt> v; v.swap(dmgDealt_); return v; }
    struct RadioMsg { std::string name, text; bool ct, ffa; };   // a bot's radio call ("Fire in the hole!"), shown to its own team
    // Radio is throttled per team so the chat is not flooded: one call at a time (the first bot that asks wins, the rest are dropped);
    // urgent ones (grenade, taking fire) only wait 2 s, the chatter (spotted, sector clear, enemy down ...) 8 s.
    std::vector<RadioMsg> takeRadio() {
        std::vector<RadioMsg> v;
        for (const auto& b : bots_.bots()) for (std::string& t : b->takeRadio()) {
            double& last = radioAt_[b->ffa ? 0 : (b->ct ? 1 : 0)];
            const bool urgent = t.rfind("Fire in the hole", 0) == 0 || t.rfind("Taking fire", 0) == 0;
            if (time_ - last < (urgent ? 2.0 : 8.0)) continue;
            last = time_; v.push_back({b->name, std::move(t), b->ct, b->ffa});
        }
        return v;
    }
    std::vector<KillEvent> takeKillEvents() { std::vector<KillEvent> v; v.swap(killEvents_); return v; }
    struct KillMsg { std::string text; float age; bool youKilled, youDied; };
    const std::vector<KillMsg>& killFeed() const { return feed_; }
    // attacker / victim: actor ids (0 = the player, bots 1..). Returns true if the victim died.
    bool damage(int attacker, int victim, float dmg, int hitgroup, cs::Id weapon);
    void teleportPlayer(float x, float y, float z, float yaw, float pitch) { pm_.setOrigin(x, y, z); player_.origin[0] = x; player_.origin[1] = y; player_.origin[2] = z; spawnYaw_ = yaw; spawnYawPending_ = true; (void)pitch; }
    void ensureNav();                                           // the bot navigation graph for the map: waits for the background build / cache load started by startNavPrebuild()
    void startNavPrebuild();                                    // starts building (or loading from the cache file) the graph on a worker thread, so New Game does not wait for it
    struct NavJob; std::shared_ptr<NavJob> navJob_;

    // ---- dropped weapons ----
    // A dying player / bot drops its primary weapon (no primary: its pistol). dropWeapon() throws the weapon in your hands (never the knife);
    // it is the pause menu's Drop button, the G key and the "drop" command. Walking over a weapon picks it up when that slot is free;
    // E / the touch "pickup" button swaps it for the one you hold. Dropped weapons keep their clip and reserve ammo.
    const std::vector<WeaponDrop>& drops() const { return drops_; }
    bool dropWeapon();                         // false: dead / frozen / holding the knife
    std::string lookedAtName() const;         // nickname of the live bot under the crosshair (line of sight, no walls in between), "" = none
    std::string droppableName() const;         // name of the weapon dropWeapon() would throw, "" = nothing to drop (the menu greys the button out)
    bool pickupWeapon(bool swap);              // grab the nearest dropped weapon in reach (swap: replaces the one in that slot)
    // ---- weapons ----
    cs::Arsenal& arsenal() { return arsenal_; }
    const cs::Arsenal& arsenal() const { return arsenal_; }
    cs::Events takeEvents();                   // anim flags + sounds accumulated since the last call (several ticks can run per frame)
    const std::vector<ShotLog>& shotLog() const { return shotLog_; }
    // View punch to add to the camera angles (degrees, GoldSrc convention: pitch - = up).
    cs::Vec3 viewPunch() const { cs::Vec3 p = arsenal_.punch(); p.x += shake_.punchPitch(); p.z += shake_.punchRoll(); return p; }   // recoil + hit / landing kick + shake roll
    void cameraShakeOffset(float o[3]) const { shake_.offset(o); }    // world-unit eye offset from screen shake (explosions)
    camshake::CamShake& camShake() { return shake_; }

    // ---- bullet holes ----
    // Every world impact of a fired bullet / pellet leaves a decal (oldest dropped past decal::kMaxInstances).
    const std::vector<decal::Instance>& decals() const { return decals_; }
    void clearDecals() { decals_.clear(); }
    // HE blast light: orange flash at the explosion that fades in ~0.45 s. Returns false when there is none; level 1 = just went off.
    bool blastLight(float pos[3], float& level) const {
        const double a = time_ - blastAt_; if (a < 0 || a > 0.45) return false;
        for (int i = 0; i < 3; ++i) pos[i] = blastPos_[i];
        level = float(1.0 - a / 0.45); return true;
    }
    const std::vector<puff::Instance>& puffs() const { return puffs_; }   // smoke at the same impacts, aged by updateEffects

    // ---- grenades (flight / blast / flash / smoke: game/grenades.h, ported from CS-Droid) ----
    const std::vector<WeaponDrop>& nadeBodies() const { return nadeBodies_; }   // grenades in flight, as drawable bodies (tumbling w_ models)
    float flashAmount() const;                 // 0..1: white screen from a flashbang (full while held, then fades)
    float smokeAmount() const;                 // 0..1: grey screen while your eye is inside a smoke cloud

    // ---- shell casings ----
    // Throws a casing from the ejection port (world position) using the view basis; adds the player's velocity like EV_EjectBrass.
    void ejectBrass(brass::Shell s, const float port[3], const float fwd[3], const float right[3], const float up[3]);
    void ejectBrassFrom(brass::Shell s, const float port[3], const float vel[3], const float fwd[3], const float right[3], const float up[3], float yaw);   // another player's gun (kill cam)
    void setRemoteVitals(int id, int health, int armor, bool helmet, int clip, int reserve, bool noAmmo, int fov, bool reloading);   // his HUD numbers, zoom and reload flag from the wire
    void updateEffects(float dt);              // once per rendered frame: moves the casings (they bounce off the map)
    const std::vector<brass::Casing>& casings() const { return brass_.casings(); }
    std::vector<brass::Bounce> takeBrassBounces() { return brass_.takeBounces(); }   // for the bounce sounds once audio exists
    // Hitboxes follow the animation: the engine hands over each bot / remote player's current skeleton (posed on hitModel()) every frame.
    // Actors without one (and the local player) use the static idle1 / crouch_idle pose.
    const mdl::Model* hitModel() const { return hbReady_ ? &hbModel_ : nullptr; }
    void clearActorPoses() { actorPose_.clear(); actorXf_.clear(); }
    // pos / yaw = where the actor is DRAWN this frame (interpolated between ticks); bullets test the hitboxes there, so what you see is what you hit.
    void setActorPose(int id, const std::vector<mdl::Mat34>& bones, const float* pos = nullptr, float yaw = 0.f) {
        actorPose_[id] = bones;
        if (pos) { DrawXf x; x.pos[0] = pos[0]; x.pos[1] = pos[1]; x.pos[2] = pos[2]; x.yaw = yaw; actorXf_[id] = x; }
    }
private:
    bool traceRay(const cs::Vec3& a, const cs::Vec3& b, cs::TraceHit& out) const;
    mutable int shooter_ = -1;                                   // actor id of whoever is firing right now (their own hull is not hit)
    int killerId_ = 0; KilledBy killedBy_;
    unsigned painSerial_ = 0; float painFrom_[2] = {0, 0};
    std::string playerName_ = "You";
    camshake::CamShake shake_;
    int kills_ = 0, deaths_ = 0; bool dead_ = false; double diedAt_ = 0;
    void killPlayer();
    // dropped weapons
    std::vector<WeaponDrop> drops_; uint32_t dropRng_ = 0xD40Fu; bool useWas_ = false;
    float dropRnd() { dropRng_ ^= dropRng_ << 13; dropRng_ ^= dropRng_ >> 17; dropRng_ ^= dropRng_ << 5; return float(dropRng_ & 0xFFFFu) / 65535.f; }
    void spawnDrop(cs::Id id, int clip, int reserve, const float pos[3], const float vel[3], float yaw, float pickupDelay, bool byPlayer = false, unsigned uid = 0);
    void dropOnDeath(const cs::Arsenal& a, const float origin[3], float yaw, const float velocity[3], bool removeFromArsenal, cs::Arsenal* mut, bool byPlayer = false);
    void updateDrops(float dt);
    void pickupTick(bool use);
    bool takeDrop(size_t index, bool swap);
    std::vector<KillMsg> feed_;
    std::vector<KillEvent> killEvents_;
    std::vector<DmgDealt> dmgDealt_;
    int netRole_ = 0, netId_ = 0; unsigned matchSerial_ = 0, dropSeq_ = 0; mutable std::vector<float> spawnFloor_; bool swapSpawns_ = false, suppressDropEv_ = false;
    int sentPhase_ = -1, sentRound_ = -1, lastWinner_ = -1; float clockT_ = 0;
    std::vector<NetRound> netRounds_; std::vector<NetDrop> netDrops_;
    void netRoundEmit(float dt);
    void applyRoundEnd(int winner);
    bool netOut_ = false; std::vector<NetHit> netHits_; std::vector<NetShot> netShots_;
    std::vector<NetNade> netNades_; unsigned nadeSeq_ = 0;
    bool teamBlocks(int attacker, int victim);                  // mp_friendlyfire off and both on one team (never for self damage; Deathmatch has no teams)
    std::vector<ShotSound> shotSounds_;
    std::vector<WorldSound> worldSounds_; uint32_t sndRng_ = 0x5EED5EEDu;
    std::string deathSound();
    uint32_t sndNext() { sndRng_ ^= sndRng_ << 13; sndRng_ ^= sndRng_ >> 17; sndRng_ ^= sndRng_ << 5; return sndRng_; }
    void queueWorldSound(const std::string& name, const float pos[3], float vol, float attn, float pitch, bool local) {
        if (worldSounds_.size() < 96) worldSounds_.push_back({name, {pos[0], pos[1], pos[2]}, vol, attn, pitch, local});
    }
    void queuePmSounds(PmGlue& pm, const float pos[3], bool local) {
        for (const PmGlue::Sound& s : pm.takeSounds()) queueWorldSound(s.name, pos, s.volume, s.attenuation, float(s.pitch) / 100.f, local);
    }
    void queueShotSound(cs::Id id, bool silenced, const float pos[3]) { if (shotSounds_.size() < 64) shotSounds_.push_back({id, silenced, {pos[0], pos[1], pos[2]}}); }
    void layDownRemote(bot::Bot& b);
    void remoteFootsteps(bot::Bot& b, float dt);
    void botGrenades(bot::Bot& b);
    void botLoot(bot::Bot& b);
    void resolveShot(int shooter, const cs::ShotEvent& s);
    void respawnBot(bot::Bot& b);
    void respawnPlayer(bool bonus = true);
    float joinWait_ = 0.f;
    void bots_afterTick(float dt);
    static int hitgroupAt(float zFrac);
    void addImpactDecal(const cs::Vec3& from, const cs::Vec3& to, const cs::TraceHit& hit);
    // Blood on walls (CS 1.6 TraceBleed): a bullet that hits a body throws splats onto the world behind the victim, along the shot.
    struct Bleed { bool valid = false; cs::Vec3 pos{}, dir{}; } bleed_;   // last body hit of the shot being resolved (set by its trace, used by damage())
    void bleedOntoWorld(const cs::Vec3& at, const cs::Vec3& dir, float dmg);
    void pushBloodDecal(const float pos[3], const float n[3]);
    // Hitboxes: bullets hit the player model's per-bone boxes (head / chest / stomach / arms / legs groups) inside the actor hull.
    void loadHitboxes(const std::string& assets);
    struct DrawXf { float pos[3]; float yaw; };
    std::map<int, DrawXf> actorXf_;                         // per actor id: drawn position + yaw (set with the pose)
    std::map<int, std::vector<mdl::Mat34>> actorPose_;     // per actor id: skeleton in the pose it is drawn in (set by the engine every frame)
    int actorHitboxes(const ActorBox& ab, const float s[3], const float e[3], float& t, int& group) const;   // 1 hit, 0 missed all boxes, -1 no data
    mdl::Model hbModel_;                                   // models/player/leet/leet.mdl: the reference skeleton + hitboxes for every player model
    std::vector<mdl::Mat34> hbStand_, hbDuck_;             // reference poses (idle1 / crouch_idle), model space, origin at the feet
    bool hbReady_ = false;
    void pushDecal(const float pos[3], const float n[3], bool puff);          // one bullet hole (+ optional wall puff), oldest dropped at the cap
    bool addExitDecal(const cs::Vec3& from, const cs::Vec3& to, const cs::TraceHit& hit);   // segment that leaves a wall: hole on the far side
    void addPenetrationExit(const cs::Vec3& entry, const cs::Vec3& entryNormal, const cs::Vec3& resume);   // bullet resumed past the wall
    std::vector<decal::Instance> decals_;
    std::vector<puff::Instance> puffs_;
    nade::World nades_; nade::Smoke smoke_; std::vector<WeaponDrop> nadeBodies_;
    double flashHold_ = 0, flashEnd_ = 0;                       // game time: full white until flashHold_, clear at flashEnd_
    uint32_t nadeRng_ = 0x9E3779B9u;
    float blastPos_[3] = {0, 0, 0}; double blastAt_ = -100;   // last HE blast (for the light)
    void throwNades(const cs::Events& ev);                      // ThrowEvents of the player's arsenal -> grenades in flight
    void explodeNade(const nade::Blast& b);                     // HE: radius damage, flash: blinds whoever sees it, smoke: a cloud
    bool nadeLos(const float a[3], const float b[3]) const;     // clear line through the world
    void nadePuff(const float pos[3], const float vel[3], float scale, float life, bool dark = false, int fire = 0, float delay = 0.f);
    void clearNades();
    uint32_t decalRng_ = 0xDECA15u;
    bool findSpawn(bool ct, float origin[3], float& yaw, int skipActor);   // free spot at / around the next spawn of that side
    void syncActors();                                                       // world_.actors = player + bots at their current positions
    void separateActors(float dt);                                           // push overlapping players / bots apart sideways (soft collision)
    bot::Manager bots_;
    nav::Graph nav_;
    PmWorld world_;
    map::Map map_;
    bool hasMap_ = false;
    int spawnIdx_[2] = {0, 0};
    float spawnYaw_ = 0; bool spawnYawPending_ = false;
    PmGlue pm_;
    PlayerState player_;
    int health_ = 100;
    std::vector<Target> targets_;
    cs::Arsenal arsenal_;
    cs::Events pending_;
    brass::Sim brass_;
    std::vector<ShotLog> shotLog_;
    eco::Economy eco_;
    bool ct_ = false; int playerModel_ = -1;
    float buyTimeLeft_ = eco::kBuyTime;
    eco::Result lastBuy_ = eco::Result::Ok; unsigned buySerial_ = 0;
    Loadout lastLoadout_, favorite_; bool autoBuy_ = false, loadoutDirty_ = false;
    Loadout snapshotLoadout() const;                       // what you carry right now
    eco::Result buyLoadout(const Loadout& l);              // Ok if anything was bought; one purchase per missing item, skips what you cannot afford
    bool doBuy(const std::string& cmd);
    void doBotCommand(const std::string& cmd);
    // game modes
    bool active_ = false; gm::Config cfg_; gm::Phase phase_ = gm::Phase::Live; float phaseT_ = 0; int round_ = 0, wins_[2] = {0, 0}; std::string banner_;
    int botSkill_ = 1; bool noBots_ = false;
    int members(bool ct) const { return bots_.count(ct) + (ct_ == ct ? 1 : 0); }   // everybody on a side, you included
    bool classic() const { return active_ && cfg_.mode == gm::Mode::Classic; }
    int vipId_ = -1, lmsAlivePrev_ = 0;
    void pickVip();                                                             // VIP mode: one random living CT becomes the VIP (pistol only, full armor)
    bool actorAlive(int actorId) const;
    void syncTeamScore();                                                       // Team Deathmatch: wins_[] = the kills of each side
    void lmsFinish(const std::string& text) { endMatch(text); }
    void modeTick(float dt);
    void beginRound();
    void finishRound(int winner);                                               // winner: 0 T, 1 CT, -1 nobody
    void endMatch(const std::string& text);
    bool pickDmSpawn(int skipActor, float o[3], float& yaw);                    // the free spawn farthest from every living enemy
    void placePlayerAt(const float o[3], float yaw);
    void giveDefaultPistol();
    double time_ = 0, playerShotAt_ = -100;
    double radioAt_[2] = {-100, -100};                    // last bot radio call per team (takeRadio throttle)
    float eyeOffset_ = 0, eyeStart_ = 0, eyeT_ = 0, lastEyeZ_ = 0;   // stand-up camera ease
    bool wasDucking_ = false;
};
