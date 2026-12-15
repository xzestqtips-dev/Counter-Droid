#pragma once
// Multiplayer (LAN discovery, or direct connect by IP / host name over the internet): phase 1 connection + discovery, 3 movement, 4 combat,
// 5 rounds / rules / weapon drops, 6 grenades (see the sections below).
//   host()    : listen server on UDP kGamePort (ENet) + answers discovery broadcasts on kDiscoveryPort
//   connect() : join a host by IP
//   scan()    : broadcast "who is hosting?" on every network interface; found() fills up as hosts answer
//   chat      : sendChat() relays through the host to everybody; popChat() returns lines to show
// Call update() every frame (also while a menu is open); it never blocks.
#include <string>
#include <vector>

class Net {
public:
    static constexpr int kGamePort = 40000, kDiscoveryPort = 40001, kMaxPlayers = 8;
    enum class Mode { Off, Host, Client };
    struct Server { std::string ip, name, map; int players = 0, max = 0, port = kGamePort; };
    // Phase 3: movement. Everybody simulates their own movement and reports it (about 30 times a second) to the host, which relays it to all.
    struct State { float o[3] = {0, 0, 0}, v[3] = {0, 0, 0}; float yaw = 0, pitch = 0; unsigned char flags = 0; char weapon[15] = {0}; unsigned char health = 100, armor = 0, clip = 0, reserve = 0, fov = 90; unsigned sendMs = 0;   // health..fov: what a spectator's HUD / scope shows (fov: his current zoom, 90 = none)
                     // sendMs: the sender's SDL_GetTicks() when he sent it (the receivers smooth with it)
                   static constexpr unsigned char kDuck = 1, kGround = 2, kAlive = 4, kReloading = 8, kNoAmmo = 16, kHelmet = 32; };
    struct Player { int id = 0; std::string name; bool ct = false; int model = 0; bool ready = false; bool hasState = false; State st; unsigned stSeq = 0, stMs = 0; };   // stSeq counts received states, stMs = SDL_GetTicks() when the latest arrived   // ready = in the match (false: still in the menu / lobby)

    Net();
    ~Net();
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;

    bool host(const std::string& playerName, const std::string& map, std::string& err);
    bool connect(const std::string& ip, int port, const std::string& playerName, std::string& err);
    void scan();                                   // start (or restart) a LAN search; results arrive over the next ~2 s
    void stop();                                   // leave / close the server / cancel a search
    void update();

    Mode mode() const { return mode_; }
    bool active() const { return mode_ != Mode::Off; }
    bool connected() const { return connected_; }  // host: always once started; client: handshake done
    bool scanning() const { return scanning_; }
    const std::vector<Server>& found() const { return found_; }
    const std::vector<Player>& players() const { return players_; }      // everybody in the session, you included (host first); others carry their latest State
    int selfId() const { return selfId_; }                               // your id in players() (host = 0)
    void setReady(bool r);                                               // you are in the match (true) / back in the menu (false); the others only see you play while ready
    void setLocal(bool ct, int model);                                   // your team / model (0..7: 4+ = CT); sent to the others when it changes
    void setLocalState(const State& s) { local_ = s; hasLocal_ = true; } // call every frame while in a match
    std::string localIp() const;                   // this device's LAN address ("" = none)
    std::string status() const;                    // one line for the menu
    std::string routerIp() const;                  // client: the host's / router's address you are connected to; host: your own LAN / hotspot address ("" = not in a session)
    int pingMs() const;                            // client: round trip to the host; host: the worst round trip of the connected clients; -1 = unknown
    std::string pauseInfo() const;                 // "Router IP 192.168.43.1:40000  Ping 12 ms" for the pause menu ("" = not in a session)
    void setMap(const std::string& m) { map_ = m; }
    void sendChat(const std::string& text);        // host: broadcast; client: ask the host to
    bool popChat(std::string& line);               // a finished chat line ("<name> text") to display

    // Phase 4: combat. The shooter resolves his own bullets against the remote actors he sees; a hit is sent to the victim (through the host),
    // who applies the damage with his own armor / health and, if he dies, announces the kill to everybody. Shots are relayed for the others'
    // animation and bullet holes. All three are reliable.
    struct Shot { unsigned char weapon = 0; float o[3] = {0, 0, 0}, f[3] = {0, 0, 1}; };                     // cs::Id, muzzle origin, unit direction
    struct Hit  { int other = 0; float dmg = 0; unsigned char hitgroup = 0, weapon = 0; };                    // sending: other = victim; received: other = attacker
    struct Kill { int killer = -1; unsigned char weapon = 0; bool headshot = false; int victim = 0; };      // sending: victim ignored; received: victim = who died
    void sendShot(const Shot& s);
    void sendHit(const Hit& h);                                                                              // h.other = victim's net id
    void sendKill(int killerId, unsigned char weapon, bool headshot);                                        // "I died": killerId = net id, -1 = nobody
    bool popShot(int& from, Shot& s);
    bool popHit(Hit& h);
    bool popKill(Kill& k);

    // Phase 5: the host drives the match. It sends the rules once (and to everybody who joins), a round message at every phase change plus a
    // clock about once a second; clients only follow. Weapons on the floor are created / taken by whoever does it and relayed.
    #pragma pack(push, 1)
    struct RoundMsg { unsigned char phase = 0, clock = 0; signed char winner = -1; int round = 0, wins[2] = {0, 0}; float phaseT = 0; char banner[48] = {0}; };
    struct CfgMsg { unsigned char mode = 0, perTeam = 5, dmPlayers = 8, friendlyFire = 0, botKnives = 0; int winRounds = 8, fragLimit = 20, startMoney = 800;
                    float timeLimit = 600, freezeTime = 5, roundTime = 115, endDelay = 4, matchEndDelay = 8; char map[32] = {0}; };
    struct DropMsg { unsigned char kind = 0, weapon = 0; unsigned uid = 0; short clip = 0, reserve = 0; float pos[3] = {0, 0, 0}, vel[3] = {0, 0, 0}, yaw = 0; };   // kind 0 = created, 1 = taken
    #pragma pack(pop)
    void sendRound(const RoundMsg& m, bool reliable);                       // host only
    void sendCfg(const CfgMsg& m);                                          // host only; also remembered for the next player who joins
    void sendDrop(const DropMsg& m);                                        // everybody
    bool popRound(RoundMsg& m);
    bool popCfg(CfgMsg& m);
    bool popDrop(DropMsg& m);

    // Phase 6: grenades. The thrower simulates his grenade and announces the throw (everybody else flies a copy of it), then announces where it went off;
    // every device runs the effects (smoke, flash, sound) and applies the blast to its own player. Reliable, relayed by the host.
    #pragma pack(push, 1)
    struct NadeMsg { unsigned char kind = 0, weapon = 0, drop = 0; unsigned uid = 0; float pos[3] = {0, 0, 0}, fwd[3] = {0, 0, 1}; float age = 0; };
    #pragma pack(pop)
    //   kind 0 = thrown: pos = where it left the hand, fwd = unit direction, age = seconds the pin had been out, drop = fell at his feet (speed 0)
    //   kind 1 = went off: pos = where
    void sendNade(const NadeMsg& m);
    bool popNade(int& from, NadeMsg& m, float& delaySec);                   // delaySec = estimated one-way time since he sent it (his link + ours)

private:
    struct Impl;
    Impl* p_;
    Mode mode_ = Mode::Off;
    bool connected_ = false, scanning_ = false;
    double scanEnd_ = 0;
    std::string name_, map_, error_;
    std::vector<Server> found_;
    std::vector<Player> players_;
    std::vector<std::string> chat_;
    struct InShot { int from; Shot s; };
    std::vector<RoundMsg> inRound_; std::vector<CfgMsg> inCfg_; std::vector<DropMsg> inDrops_; std::string cfgBlob_;
    struct InNade { int from; NadeMsg m; float delay; };
    std::vector<InNade> inNades_;
    std::vector<InShot> inShots_; std::vector<Hit> inHits_; std::vector<Kill> inKills_;
    int selfId_ = 0; bool localReady_ = false; bool localCt_ = false; int localModel_ = 0; State local_; bool hasLocal_ = false; unsigned lastSend_ = 0;
    void sendRoster();
    void discoveryPoll();
};
