#pragma once

#include <string>
#include <utility>
#include <vector>

class Net {
public:
    static constexpr int kGamePort = 40000, kDiscoveryPort = 40001, kMaxPlayers = 8;
    enum class Mode { Off, Host, Client };

    struct Server {
        std::string ip, name, map;
        int players = 0, max = 0, port = kGamePort;
    };

    struct State {
        float o[3] = {0, 0, 0}, v[3] = {0, 0, 0};
        float yaw = 0, pitch = 0;
        unsigned char flags = 0;
        char weapon[15] = {0};
        unsigned char health = 100, armor = 0, clip = 0, reserve = 0, fov = 90;
        unsigned sendMs = 0;

        static constexpr unsigned char kDuck = 1, kGround = 2, kAlive = 4, kReloading = 8,
                                       kNoAmmo = 16, kHelmet = 32;
    };

    struct Player {
        int id = 0;
        std::string name;
        bool ct = false;
        int model = 0;
        bool ready = false;
        bool hasState = false;
        State st;
        unsigned stSeq = 0, stMs = 0;
    };

    Net();
    ~Net();
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;

    bool host(const std::string& playerName, const std::string& map, std::string& err);
    bool connect(const std::string& ip, int port, const std::string& playerName, std::string& err);
    void scan();
    void stop();
    void update();

    Mode mode() const { return mode_; }

    bool active() const { return mode_ != Mode::Off; }

    bool connected() const { return connected_; }

    bool scanning() const { return scanning_; }

    const std::vector<Server>& found() const { return found_; }

    const std::vector<Player>& players() const { return players_; }

    int selfId() const { return selfId_; }

    void setReady(bool r);
    void setLocal(bool ct, int model);

    void setLocalState(const State& s) {
        local_ = s;
        hasLocal_ = true;
    }

    std::string localIp() const;
    std::string status() const;
    std::string routerIp() const;
    int pingMs() const;
    std::string pauseInfo() const;

    void setMap(const std::string& m) { map_ = m; }

    void sendChat(const std::string& text);
    bool popChat(std::string& line);

    struct Shot {
        unsigned char weapon = 0;
        float o[3] = {0, 0, 0}, f[3] = {0, 0, 1};
    };

    struct Hit {
        int other = 0;
        float dmg = 0;
        unsigned char hitgroup = 0, weapon = 0;
    };

    struct Kill {
        int killer = -1;
        unsigned char weapon = 0;
        bool headshot = false;
        int victim = 0;
    };

    void sendShot(const Shot& s);
    void sendHit(const Hit& h);
    void sendKill(int killerId, unsigned char weapon, bool headshot);
    bool popShot(int& from, Shot& s);
    bool popHit(Hit& h);
    bool popKill(Kill& k);

#pragma pack(push, 1)

    struct RoundMsg {
        unsigned char phase = 0, clock = 0;
        signed char winner = -1;
        int round = 0, wins[2] = {0, 0};
        float phaseT = 0;
        char banner[48] = {0};
    };

    struct CfgMsg {
        unsigned char mode = 0, perTeam = 5, dmPlayers = 8, friendlyFire = 0, botKnives = 0;
        int winRounds = 8, fragLimit = 20, startMoney = 800;
        float timeLimit = 600, freezeTime = 5, roundTime = 115, endDelay = 4, matchEndDelay = 8;
        char map[32] = {0};
    };

    struct DropMsg {
        unsigned char kind = 0, weapon = 0;
        unsigned uid = 0;
        short clip = 0, reserve = 0;
        float pos[3] = {0, 0, 0}, vel[3] = {0, 0, 0}, yaw = 0;
    };

#pragma pack(pop)
    void sendRound(const RoundMsg& m, bool reliable);
    void sendCfg(const CfgMsg& m);
    void sendDrop(const DropMsg& m);
    bool popRound(RoundMsg& m);
    bool popCfg(CfgMsg& m);
    bool popDrop(DropMsg& m);

#pragma pack(push, 1)

    struct NadeMsg {
        unsigned char kind = 0, weapon = 0, drop = 0;
        unsigned uid = 0;
        float pos[3] = {0, 0, 0}, fwd[3] = {0, 0, 1};
        float age = 0;
    };

#pragma pack(pop)

    void sendVoice(const std::string& data);
    bool popVoice(int& from, std::string& data);

    void sendNade(const NadeMsg& m);
    bool popNade(int& from, NadeMsg& m, float& delaySec);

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
    std::vector<std::pair<int, std::string>> inVoice_;

    struct InShot {
        int from;
        Shot s;
    };

    std::vector<RoundMsg> inRound_;
    std::vector<CfgMsg> inCfg_;
    std::vector<DropMsg> inDrops_;
    std::string cfgBlob_;

    struct InNade {
        int from;
        NadeMsg m;
        float delay;
    };

    std::vector<InNade> inNades_;
    std::vector<InShot> inShots_;
    std::vector<Hit> inHits_;
    std::vector<Kill> inKills_;
    int selfId_ = 0;
    bool localReady_ = false;
    bool localCt_ = false;
    int localModel_ = 0;
    State local_;
    bool hasLocal_ = false;
    unsigned lastSend_ = 0;
    void sendRoster();
    void hostChat(int fromId, const std::string& body);
    void sysLine(const std::string& text);
    void voteCheck();
    void voteTick();
    void discoveryPoll();
};
