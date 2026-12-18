#include "net/net.h"
#include <enet/enet.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;

static void closeSock(SOCKET s) {
    closesocket(s);
}

static void setNonBlock(SOCKET s) {
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
}

static const SOCKET kBadSock = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int SOCKET;

static void closeSock(SOCKET s) {
    close(s);
}

static void setNonBlock(SOCKET s) {
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
}

static const SOCKET kBadSock = -1;
#endif

namespace {
enum Msg : unsigned char {
    kHello = 1,
    kRoster = 2,
    kChatUp = 3,
    kChatDown = 4,
    kWelcome = 5,
    kInfo = 6,
    kState = 7,
    kWorld = 8,
    kShotUp = 9,
    kShotDown = 10,
    kHitUp = 11,
    kHitDown = 12,
    kKillUp = 13,
    kKillDown = 14,
    kRound = 15,
    kCfg = 16,
    kDropUp = 17,
    kDropDown = 18,
    kNadeUp = 19,
    kNadeDown = 20,
    kDup = 21,
    kVoiceUp = 22,
    kVoiceDown = 23
};

constexpr const char* kMagicAsk = "CS16?1";
constexpr const char* kMagicAns = "CS16!1";
constexpr const char* kProto = "CS16NET8";

bool sane(const std::string& s) {
    for (char c : s) {
        if (c == '|' || c == '\n' || (unsigned char)c < 32) {
            return false;
        }
    }
    return true;
}

std::string clean(std::string s) {
    for (char& c : s) {
        if (c == '|' || c == '\n' || (unsigned char)c < 32) {
            c = '_';
        }
    }
    return s;
}

std::vector<std::string> split(const std::string& s, char d) {
    std::vector<std::string> v;
    size_t p = 0;
    for (;;) {
        size_t e = s.find(d, p);
        v.push_back(s.substr(p, e == std::string::npos ? e : e - p));
        if (e == std::string::npos) {
            break;
        }
        p = e + 1;
    }
    return v;
}

#pragma pack(push, 1)

struct WShot {
    unsigned char weapon;
    float o[3], f[3];
};

struct WHit {
    unsigned char other, hitgroup, weapon;
    float dmg;
};

struct WKill {
    signed char killer;
    unsigned char weapon, headshot, victim;
};

struct WNade {
    unsigned char kind, weapon, drop;
    unsigned uid;
    float pos[3], fwd[3];
    float age;
    unsigned short delayMs;
};

#pragma pack(pop)

template <class T> std::string pack(const T& v, int idPrefix = -1) {
    std::string s;
    if (idPrefix >= 0) {
        s += char(idPrefix);
    }
    s.append((const char*)&v, sizeof v);
    return s;
}

template <class T> bool unpack(const std::string& b, size_t off, T& v) {
    if (b.size() < off + sizeof v) {
        return false;
    }
    std::memcpy(&v, b.data() + off, sizeof v);
    return true;
}

bool finite3(const void* p) {
    float v[3];
    std::memcpy(v, p, sizeof v);
    for (int i = 0; i < 3; ++i) {
        if (!(v[i] > -1e6f && v[i] < 1e6f)) {
            return false;
        }
    }
    return true;
}

// Combat events (shots, hits, kills) go out twice: once reliable and once as an immediate
// unsequenced copy. On a lossy long-distance link a lost reliable packet waits for ENet's
// retransmit timer (several times the ping); the twin usually arrives on time. The receiver keeps
// the first copy and drops the second using a per-sender sequence window.
struct Dedup {
    bool init = false;
    unsigned short hi = 0;
    unsigned long long bits = 0;

    bool seen(unsigned short s) {
        if (!init) {
            init = true;
            hi = s;
            bits = 1;
            return false;
        }
        const int d = (short)(unsigned short)(s - hi);
        if (d > 0) {
            bits = d >= 64 ? 0 : bits << d;
            bits |= 1;
            hi = s;
            return false;
        }
        const int k = -d;
        if (k >= 64) {
            return true;
        }
        const unsigned long long m = 1ull << k;
        if (bits & m) {
            return true;
        }
        bits |= m;
        return false;
    }
};

unsigned short g_dupSeq = 0;

bool critical(unsigned char t) {
    return t == kShotUp || t == kShotDown || t == kHitUp || t == kHitDown || t == kKillUp ||
           t == kKillDown;
}
} // namespace

struct Net::Impl {
    ENetHost* host = nullptr;
    ENetPeer* server = nullptr;
    SOCKET dsock = kBadSock;
    SOCKET ssock = kBadSock;
    bool enetUp = false;
    std::map<int, Dedup> dedup;
    struct Vote {
        int target = -1;
        unsigned end = 0;
        std::set<int> yes, no;
    } vote;
};

Net::Net() : p_(new Impl) {
#ifdef _WIN32
    WSADATA d;
    WSAStartup(MAKEWORD(2, 2), &d);
#endif
    p_->enetUp = enet_initialize() == 0;
}

Net::~Net() {
    stop();
    if (p_->enetUp) {
        enet_deinitialize();
    }
    delete p_;
}

static std::vector<std::string> broadcastTargets() {
    std::vector<std::string> out;
#ifndef _WIN32
    ifaddrs* ifa = nullptr;
    if (getifaddrs(&ifa) == 0) {
        for (ifaddrs* i = ifa; i; i = i->ifa_next) {
            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) ||
                (i->ifa_flags & IFF_LOOPBACK)) {
                continue;
            }
            if (!i->ifa_netmask) {
                continue;
            }
            const uint32_t ip = ((sockaddr_in*)i->ifa_addr)->sin_addr.s_addr,
                           mask = ((sockaddr_in*)i->ifa_netmask)->sin_addr.s_addr, b = ip | ~mask;
            char buf[INET_ADDRSTRLEN];
            in_addr a;
            a.s_addr = b;
            if (inet_ntop(AF_INET, &a, buf, sizeof buf)) {
                out.push_back(buf);
            }
            const uint32_t m = ntohl(mask), net = ntohl(ip) & m;
            if (m >= 0xffffff00u) {
                for (uint32_t h = 1; h < ~m; ++h) {
                    a.s_addr = htonl(net + h);
                    if (a.s_addr != ip && inet_ntop(AF_INET, &a, buf, sizeof buf)) {
                        out.push_back(buf);
                    }
                }
            }
        }
        freeifaddrs(ifa);
    }
#endif
    out.push_back("255.255.255.255");
    return out;
}

std::string Net::localIp() const {
#ifndef _WIN32
    ifaddrs* ifa = nullptr;
    std::string best;
    int bestScore = -1;
    if (getifaddrs(&ifa) == 0) {
        for (ifaddrs* i = ifa; i; i = i->ifa_next) {
            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) ||
                (i->ifa_flags & IFF_LOOPBACK)) {
                continue;
            }
            char buf[INET_ADDRSTRLEN];
            if (!inet_ntop(AF_INET, &((sockaddr_in*)i->ifa_addr)->sin_addr, buf, sizeof buf)) {
                continue;
            }
            const std::string s = buf;
            const int score = s.rfind("192.168.", 0) == 0   ? 3
                              : s.rfind("10.", 0) == 0      ? 2
                              : s.rfind("172.", 0) == 0     ? 2
                              : s.rfind("169.254.", 0) == 0 ? 0
                                                            : 1;
            if (score > bestScore) {
                bestScore = score;
                best = s;
            }
        }
        freeifaddrs(ifa);
    }
    return best;
#else
    return std::string();
#endif
}

static SOCKET udpSocket(bool bindDiscovery, bool broadcast) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == kBadSock) {
        return s;
    }
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&on, sizeof on);
    if (broadcast) {
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char*)&on, sizeof on);
    }
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(bindDiscovery ? Net::kDiscoveryPort : 0);
    if (bind(s, (sockaddr*)&a, sizeof a) != 0) {
        closeSock(s);
        return kBadSock;
    }
    setNonBlock(s);
    return s;
}

bool Net::host(const std::string& playerName, const std::string& map, std::string& err) {
    stop();
    error_.clear();
    if (!p_->enetUp) {
        err = "network unavailable";
        return false;
    }
    ENetAddress addr{};
    addr.host = ENET_HOST_ANY;
    addr.port = kGamePort;
    p_->host = enet_host_create(&addr, kMaxPlayers - 1, 2, 0, 0);
    if (!p_->host) {
        err = "port " + std::to_string(kGamePort) + " is busy";
        return false;
    }
    p_->dsock = udpSocket(true, false);
    name_ = clean(playerName);
    map_ = clean(map);
    mode_ = Mode::Host;
    connected_ = true;
    selfId_ = 0;
    players_.assign(1, Player());
    players_[0].name = name_;
    players_[0].ct = localCt_;
    players_[0].model = localModel_;
    players_[0].ready = localReady_;
    return true;
}

bool Net::connect(const std::string& ip, int port, const std::string& playerName,
                  std::string& err) {
    stop();
    if (!p_->enetUp) {
        err = "network unavailable";
        return false;
    }
    ENetAddress addr{};
    if (ip.empty() || (enet_address_set_host_ip(&addr, ip.c_str()) != 0 &&
                       enet_address_set_host(&addr, ip.c_str()) != 0)) {
        err = "bad address";
        return false;
    }
    addr.port = (enet_uint16)port;
    p_->host = enet_host_create(nullptr, 1, 2, 0, 0);
    if (!p_->host) {
        err = "could not start the client";
        return false;
    }
    p_->server = enet_host_connect(p_->host, &addr, 2, 0);
    if (!p_->server) {
        enet_host_destroy(p_->host);
        p_->host = nullptr;
        err = "could not connect";
        return false;
    }
    name_ = clean(playerName);
    mode_ = Mode::Client;
    connected_ = false;
    error_.clear();
    players_.clear();
    selfId_ = -1;
    return true;
}

void Net::stop() {
    if (p_->host) {
        if (mode_ == Mode::Client && p_->server && connected_) {
            enet_peer_disconnect(p_->server, 0);
            enet_host_flush(p_->host);
        } else if (mode_ == Mode::Host) {
            for (size_t i = 0; i < p_->host->peerCount; ++i) {
                if (p_->host->peers[i].state == ENET_PEER_STATE_CONNECTED) {
                    enet_peer_disconnect(&p_->host->peers[i], 2);
                }
            }
            enet_host_flush(p_->host);
        }
        enet_host_destroy(p_->host);
    }
    p_->host = nullptr;
    p_->server = nullptr;
    if (p_->dsock != kBadSock) {
        closeSock(p_->dsock);
        p_->dsock = kBadSock;
    }
    if (p_->ssock != kBadSock) {
        closeSock(p_->ssock);
        p_->ssock = kBadSock;
    }
    mode_ = Mode::Off;
    connected_ = false;
    scanning_ = false;
    localReady_ = false;
    players_.clear();
    inShots_.clear();
    inHits_.clear();
    inKills_.clear();
    inRound_.clear();
    inCfg_.clear();
    inDrops_.clear();
    inNades_.clear();
    inVoice_.clear();
    cfgBlob_.clear();
    p_->dedup.clear();
}

void Net::scan() {
    if (p_->ssock != kBadSock) {
        closeSock(p_->ssock);
    }
    found_.clear();
    error_.clear();
    p_->ssock = udpSocket(false, true);
    if (p_->ssock == kBadSock) {
        scanning_ = false;
        return;
    }
    for (const std::string& t : broadcastTargets()) {
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(kDiscoveryPort);
        if (inet_pton(AF_INET, t.c_str(), &to.sin_addr) == 1) {
            sendto(p_->ssock, kMagicAsk, (int)std::strlen(kMagicAsk), 0, (sockaddr*)&to, sizeof to);
        }
    }
    scanning_ = true;
    scanEnd_ = double(SDL_GetTicks()) / 1000.0 + 2.0;
}

void Net::discoveryPoll() {
    char buf[256];
    if (p_->dsock != kBadSock) {
        for (int n = 0; n < 8; ++n) {
            sockaddr_in from{};
            socklen_t fl = sizeof from;
            const int len = (int)recvfrom(p_->dsock, buf, sizeof buf - 1, 0, (sockaddr*)&from, &fl);
            if (len <= 0) {
                break;
            }
            buf[len] = 0;
            if (std::strcmp(buf, kMagicAsk) != 0) {
                continue;
            }
            const std::string ans = std::string(kMagicAns) + "|" + name_ + "|" + map_ + "|" +
                                    std::to_string(players_.size()) + "|" +
                                    std::to_string(kMaxPlayers) + "|" + std::to_string(kGamePort);
            sendto(p_->dsock, ans.c_str(), (int)ans.size(), 0, (sockaddr*)&from, fl);
        }
    }
    if (p_->ssock != kBadSock) {
        for (int n = 0; n < 16; ++n) {
            sockaddr_in from{};
            socklen_t fl = sizeof from;
            const int len = (int)recvfrom(p_->ssock, buf, sizeof buf - 1, 0, (sockaddr*)&from, &fl);
            if (len <= 0) {
                break;
            }
            buf[len] = 0;
            const std::vector<std::string> f = split(buf, '|');
            if (f.size() != 6 || f[0] != kMagicAns) {
                continue;
            }
            char ip[INET_ADDRSTRLEN] = {0};
            inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
            Server s;
            s.ip = ip;
            s.name = f[1];
            s.map = f[2];
            s.players = std::atoi(f[3].c_str());
            s.max = std::atoi(f[4].c_str());
            s.port = std::atoi(f[5].c_str());
            bool dup = false;
            for (const Server& o : found_) {
                if (o.ip == s.ip && o.port == s.port) {
                    dup = true;
                }
            }
            if (!dup) {
                found_.push_back(s);
            }
        }
        if (double(SDL_GetTicks()) / 1000.0 > scanEnd_) {
            scanning_ = false;
            closeSock(p_->ssock);
            p_->ssock = kBadSock;
            if (found_.empty()) {
                error_ = "No servers found";
            }
        }
    }
}

static void sendTo(ENetPeer* peer, Msg t, const std::string& body, bool reliable = true) {
    std::string d(1, char(t));
    d += body;
    if (reliable && critical(t)) {
        const unsigned short seq = ++g_dupSeq;
        std::string w(1, char(kDup));
        w += char(seq & 0xFF);
        w += char(seq >> 8);
        w += d;
        enet_peer_send(peer, 0, enet_packet_create(w.data(), w.size(), ENET_PACKET_FLAG_RELIABLE));
        enet_host_flush(
            peer->host); // ENet bundles queued commands: send the twin in its own datagram
        enet_peer_send(peer, 1,
                       enet_packet_create(w.data(), w.size(), ENET_PACKET_FLAG_UNSEQUENCED));
        return;
    }
    ENetPacket* pk =
        enet_packet_create(d.data(), d.size(), reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
    enet_peer_send(peer, reliable ? 0 : 1, pk);
}

static Net::Player* findPlayer(std::vector<Net::Player>& v, int id) {
    for (auto& p : v) {
        if (p.id == id) {
            return &p;
        }
    }
    return nullptr;
}

static ENetPeer* peerOf(ENetHost* host, const std::vector<Net::Player>& players, int id) {
    for (size_t i = 0; i < host->peerCount; ++i) {
        ENetPeer* pr = &host->peers[i];
        if (pr->state != ENET_PEER_STATE_CONNECTED || int(pr->incomingPeerID) + 1 != id) {
            continue;
        }
        for (const auto& p : players) {
            if (p.id == id) {
                return pr;
            }
        }
    }
    return nullptr;
}

static void toClients(ENetHost* host, const std::vector<Net::Player>& players, Msg t,
                      const std::string& body, bool reliable, ENetPeer* skip = nullptr) {
    for (size_t i = 0; i < host->peerCount; ++i) {
        ENetPeer* pr = &host->peers[i];
        if (pr == skip || pr->state != ENET_PEER_STATE_CONNECTED) {
            continue;
        }
        bool known = false;
        for (const auto& p : players) {
            if (p.id == int(pr->incomingPeerID) + 1) {
                known = true;
            }
        }
        if (known) {
            sendTo(pr, t, body, reliable);
        }
    }
}

void Net::sendRoster() {
    if (mode_ != Mode::Host) {
        return;
    }
    std::string body;
    for (size_t i = 0; i < players_.size(); ++i) {
        const Player& p = players_[i];
        if (i) {
            body += '\n';
        }
        body += std::to_string(p.id) + "|" + p.name + "|" + (p.ct ? "1" : "0") + "|" +
                std::to_string(p.model) + "|" + (p.ready ? "1" : "0");
    }
    toClients(p_->host, players_, kRoster, body, true);
}

void Net::setLocal(bool ct, int model) {
    localCt_ = ct;
    localModel_ = model;
    if (mode_ == Mode::Host) {
        if (Player* me = findPlayer(players_, 0)) {
            me->ct = ct;
            me->model = model;
        }
        sendRoster();
    } else if (mode_ == Mode::Client && connected_) {
        sendTo(p_->server, kInfo,
               std::string(ct ? "1" : "0") + "|" + std::to_string(model) + "|" +
                   (localReady_ ? "1" : "0"));
    }
}

void Net::setReady(bool r) {
    localReady_ = r;
    if (mode_ == Mode::Host) {
        if (Player* me = findPlayer(players_, 0)) {
            me->ready = r;
        }
        sendRoster();
    } else if (mode_ == Mode::Client && connected_) {
        sendTo(p_->server, kInfo,
               std::string(localCt_ ? "1" : "0") + "|" + std::to_string(localModel_) + "|" +
                   (r ? "1" : "0"));
    }
}

static std::string packState(const Net::State& s) {
    return std::string((const char*)&s, sizeof s);
}

static bool unpackState(const unsigned char* d, size_t n, Net::State& out) {
    if (n < sizeof(Net::State)) {
        return false;
    }
    std::memcpy(&out, d, sizeof out);
    out.weapon[sizeof out.weapon - 1] = 0;
    return true;
}

void Net::update() {
    discoveryPoll();
    if (!p_->host) {
        return;
    }
    if (mode_ == Mode::Host) {
        voteTick();
    }
    ENetEvent ev;
    while (enet_host_service(p_->host, &ev, 0) > 0) {
        switch (ev.type) {
        case ENET_EVENT_TYPE_CONNECT:
            p_->dedup.erase(mode_ == Mode::Host ? int(ev.peer->incomingPeerID) : -1);
            enet_peer_timeout(ev.peer, 16, 5000, 18000);
            enet_peer_throttle_configure(ev.peer, ENET_PEER_PACKET_THROTTLE_INTERVAL,
                                         ENET_PEER_PACKET_THROTTLE_ACCELERATION, 0);
            if (mode_ == Mode::Host) {
                ev.peer->data = (void*)(uintptr_t)(SDL_GetTicks() | 1u);
            }
            if (mode_ == Mode::Client) {
                sendTo(p_->server, kHello,
                       std::string(kProto) + "|" + name_ + "|" + (localCt_ ? "1" : "0") + "|" +
                           std::to_string(localModel_));
            }
            break;
        case ENET_EVENT_TYPE_RECEIVE: {
            const unsigned char* d = ev.packet->data;
            size_t n = ev.packet->dataLength;
            bool twin = false;
            if (n >= 4 && d[0] == kDup) {
                const int key = mode_ == Mode::Host ? int(ev.peer->incomingPeerID) : -1;
                if (p_->dedup[key].seen((unsigned short)(d[1] | (d[2] << 8)))) {
                    twin = true;
                } else {
                    d += 3;
                    n -= 3;
                }
            }
            if (!twin && n >= 1) {
                const std::string body((const char*)d + 1, n - 1);
                if (mode_ == Mode::Host) {
                    const int id = int(ev.peer->incomingPeerID) + 1;
                    Player* pl = findPlayer(players_, id);
                    if (d[0] == kHello && !pl) {
                        const std::vector<std::string> f = split(body, '|');
                        if (f.size() != 4 || f[0] != kProto || !sane(f[1]) || f[1].empty() ||
                            int(players_.size()) >= kMaxPlayers) {
                            enet_peer_disconnect(ev.peer, 1);
                        } else {
                            std::string nm = f[1];
                            int k = 2;
                            auto taken = [&](const std::string& s) {
                                for (const auto& q : players_) {
                                    if (q.name == s) {
                                        return true;
                                    }
                                }
                                return false;
                            };
                            while (taken(nm)) {
                                nm = f[1] + "(" + std::to_string(k++) + ")";
                            }
                            Player np;
                            np.id = id;
                            np.name = nm;
                            np.ct = f[2] == "1";
                            np.model = std::clamp(std::atoi(f[3].c_str()), 0, 7);
                            players_.push_back(np);
                            sendTo(ev.peer, kWelcome, std::to_string(id));
                            if (!cfgBlob_.empty()) {
                                sendTo(ev.peer, kCfg, cfgBlob_);
                            }
                            sendRoster();
                            chat_.push_back(nm + " joined the game");
                            toClients(p_->host, players_, kChatDown, nm + " joined the game", true,
                                      ev.peer);
                        }
                    } else if (pl) {
                        if (d[0] == kChatUp && !body.empty() && body.size() <= 100) {
                            hostChat(pl->id, body);
                        } else if (d[0] == kInfo) {
                            const std::vector<std::string> f = split(body, '|');
                            if (f.size() == 3) {
                                pl->ct = f[0] == "1";
                                pl->model = std::clamp(std::atoi(f[1].c_str()), 0, 7);
                                pl->ready = f[2] == "1";
                                sendRoster();
                            }
                        } else if (d[0] == kState) {
                            State s;
                            if (unpackState(d + 1, n - 1, s)) {
                                pl->st = s;
                                pl->hasState = true;
                                ++pl->stSeq;
                                pl->stMs = (unsigned)SDL_GetTicks();
                            }
                        } else if (d[0] == kVoiceUp && body.size() == 160) {
                            if (inVoice_.size() < 64) {
                                inVoice_.push_back({id, body});
                            }
                            toClients(p_->host, players_, kVoiceDown, char(id) + body, false,
                                      ev.peer);
                        } else if (d[0] == kShotUp) {
                            WShot w;
                            if (unpack(body, 0, w) && finite3(w.o) && finite3(w.f)) {
                                InShot is;
                                is.from = id;
                                is.s.weapon = w.weapon;
                                std::memcpy(is.s.o, w.o, sizeof w.o);
                                std::memcpy(is.s.f, w.f, sizeof w.f);
                                inShots_.push_back(is);
                                toClients(p_->host, players_, kShotDown, pack(w, id), true,
                                          ev.peer);
                            }
                        } else if (d[0] == kHitUp) {
                            WHit w;
                            if (unpack(body, 0, w) && w.dmg > 0.f && w.dmg < 1000.f) {
                                const int victim = w.other;
                                w.other = (unsigned char)id;
                                if (victim == 0) {
                                    Hit h;
                                    h.other = id;
                                    h.dmg = w.dmg;
                                    h.hitgroup = w.hitgroup;
                                    h.weapon = w.weapon;
                                    inHits_.push_back(h);
                                } else if (ENetPeer* vp = peerOf(p_->host, players_, victim)) {
                                    sendTo(vp, kHitDown, pack(w), true);
                                }
                            }
                        } else if (d[0] == kDropUp) {
                            DropMsg w;
                            if (unpack(body, 0, w) && w.kind <= 1 && finite3(w.pos) &&
                                finite3(w.vel)) {
                                inDrops_.push_back(w);
                                toClients(p_->host, players_, kDropDown, pack(w), true, ev.peer);
                            }
                        } else if (d[0] == kNadeUp) {
                            WNade w;
                            if (unpack(body, 0, w) && w.kind <= 1 && finite3(w.pos) &&
                                finite3(w.fwd) && w.age >= 0.f && w.age < 10.f) {
                                const float rtt = float(ev.peer->roundTripTime);
                                InNade in;
                                in.from = id;
                                in.delay = rtt * 0.0005f;
                                in.m.kind = w.kind;
                                in.m.weapon = w.weapon;
                                in.m.drop = w.drop;
                                in.m.uid = w.uid;
                                in.m.age = w.age;
                                std::memcpy(in.m.pos, w.pos, sizeof w.pos);
                                std::memcpy(in.m.fwd, w.fwd, sizeof w.fwd);
                                if (inNades_.size() < 64) {
                                    inNades_.push_back(in);
                                }
                                w.delayMs = (unsigned short)std::min(rtt * 0.5f, 5000.f);
                                toClients(p_->host, players_, kNadeDown, pack(w, id), true,
                                          ev.peer);
                            }
                        } else if (d[0] == kKillUp) {
                            WKill w;
                            if (unpack(body, 0, w)) {
                                w.victim = (unsigned char)id;
                                Kill k;
                                k.killer = w.killer;
                                k.weapon = w.weapon;
                                k.headshot = w.headshot != 0;
                                k.victim = id;
                                inKills_.push_back(k);
                                toClients(p_->host, players_, kKillDown, pack(w), true, ev.peer);
                            }
                        }
                    }
                } else {
                    if (d[0] == kWelcome) {
                        selfId_ = std::atoi(body.c_str());
                    } else if (d[0] == kRoster) {
                        std::vector<Player> np;
                        for (const std::string& line : split(body, '\n')) {
                            const std::vector<std::string> f = split(line, '|');
                            if (f.size() != 5) {
                                continue;
                            }
                            Player q;
                            q.id = std::atoi(f[0].c_str());
                            q.name = f[1];
                            q.ct = f[2] == "1";
                            q.model = std::clamp(std::atoi(f[3].c_str()), 0, 7);
                            q.ready = f[4] == "1";
                            if (const Player* old = findPlayer(players_, q.id)) {
                                q.hasState = old->hasState;
                                q.st = old->st;
                                q.stSeq = old->stSeq;
                                q.stMs = old->stMs;
                            }
                            np.push_back(q);
                        }
                        players_.swap(np);
                        connected_ = true;
                    } else if (d[0] == kChatDown) {
                        chat_.push_back(body);
                    } else if (d[0] == kVoiceDown && body.size() == 161) {
                        if (inVoice_.size() < 64) {
                            inVoice_.push_back({(unsigned char)body[0], body.substr(1)});
                        }
                    } else if (d[0] == kShotDown) {
                        WShot w;
                        if (body.size() >= 1 && unpack(body, 1, w) && finite3(w.o) &&
                            finite3(w.f)) {
                            InShot is;
                            is.from = (unsigned char)body[0];
                            is.s.weapon = w.weapon;
                            std::memcpy(is.s.o, w.o, sizeof w.o);
                            std::memcpy(is.s.f, w.f, sizeof w.f);
                            inShots_.push_back(is);
                        }
                    } else if (d[0] == kHitDown) {
                        WHit w;
                        if (unpack(body, 0, w)) {
                            Hit h;
                            h.other = w.other;
                            h.dmg = w.dmg;
                            h.hitgroup = w.hitgroup;
                            h.weapon = w.weapon;
                            inHits_.push_back(h);
                        }
                    } else if (d[0] == kNadeDown) {
                        WNade w;
                        if (body.size() >= 1 && unpack(body, 1, w) && w.kind <= 1 &&
                            finite3(w.pos) && finite3(w.fwd) && w.age >= 0.f && w.age < 10.f) {
                            InNade in;
                            in.from = (unsigned char)body[0];
                            in.delay =
                                (float(w.delayMs) +
                                 (p_->server ? float(p_->server->roundTripTime) * 0.5f : 0.f)) *
                                0.001f;
                            in.m.kind = w.kind;
                            in.m.weapon = w.weapon;
                            in.m.drop = w.drop;
                            in.m.uid = w.uid;
                            in.m.age = w.age;
                            std::memcpy(in.m.pos, w.pos, sizeof w.pos);
                            std::memcpy(in.m.fwd, w.fwd, sizeof w.fwd);
                            if (inNades_.size() < 64) {
                                inNades_.push_back(in);
                            }
                        }
                    } else if (d[0] == kRound) {
                        RoundMsg w;
                        if (unpack(body, 0, w)) {
                            w.banner[sizeof w.banner - 1] = 0;
                            inRound_.push_back(w);
                        }
                    } else if (d[0] == kCfg) {
                        CfgMsg w;
                        if (unpack(body, 0, w)) {
                            w.map[sizeof w.map - 1] = 0;
                            inCfg_.push_back(w);
                        }
                    } else if (d[0] == kDropDown) {
                        DropMsg w;
                        if (unpack(body, 0, w) && w.kind <= 1 && finite3(w.pos) && finite3(w.vel)) {
                            inDrops_.push_back(w);
                        }
                    } else if (d[0] == kKillDown) {
                        WKill w;
                        if (unpack(body, 0, w)) {
                            Kill k;
                            k.killer = w.killer;
                            k.weapon = w.weapon;
                            k.headshot = w.headshot != 0;
                            k.victim = w.victim;
                            inKills_.push_back(k);
                        }
                    } else if (d[0] == kWorld && n >= 2) {
                        const size_t cnt = d[1], rec = 1 + sizeof(State);
                        for (size_t i = 0; i < cnt && 2 + (i + 1) * rec <= n; ++i) {
                            const unsigned char* r = d + 2 + i * rec;
                            State s;
                            if (!unpackState(r + 1, sizeof(State), s)) {
                                continue;
                            }
                            if (Player* q = findPlayer(players_, r[0])) {
                                if (q->id != selfId_ &&
                                    (!q->hasState || s.sendMs != q->st.sendMs)) {
                                    q->st = s;
                                    q->hasState = true;
                                    ++q->stSeq;
                                    q->stMs = (unsigned)SDL_GetTicks();
                                }
                            }
                        }
                    }
                }
            }
            enet_packet_destroy(ev.packet);
            break;
        }
        case ENET_EVENT_TYPE_DISCONNECT:
            p_->dedup.erase(mode_ == Mode::Host ? int(ev.peer->incomingPeerID) : -1);
            if (mode_ == Mode::Host) {
                const int id = int(ev.peer->incomingPeerID) + 1;
                for (size_t i = 0; i < players_.size(); ++i) {
                    if (players_[i].id == id) {
                        const std::string nm = players_[i].name;
                        players_.erase(players_.begin() + long(i));
                        sendRoster();
                        chat_.push_back(nm + " left the game");
                        toClients(p_->host, players_, kChatDown, nm + " left the game", true);
                        break;
                    }
                }
            } else {
                error_ = connected_     ? "Host closed the game"
                         : ev.data == 1 ? "Server is full or running a different version"
                                        : "Connection failed";
                enet_host_destroy(p_->host);
                p_->host = nullptr;
                p_->server = nullptr;
                mode_ = Mode::Off;
                connected_ = false;
                players_.clear();
                return;
            }
            break;
        default: break;
        }
    }
    if (mode_ == Mode::Host) {
        const unsigned t = (unsigned)SDL_GetTicks();
        for (size_t i = 0; i < p_->host->peerCount; ++i) {
            ENetPeer* pr = &p_->host->peers[i];
            if (pr->state != ENET_PEER_STATE_CONNECTED || !pr->data) {
                continue;
            }
            if (peerOf(p_->host, players_, int(pr->incomingPeerID) + 1)) {
                pr->data = nullptr;
                continue;
            }
            if (t - (unsigned)(uintptr_t)pr->data > 5000u) {
                enet_peer_disconnect(pr, 1);
                pr->data = nullptr;
            }
        }
    }

    const unsigned now = (unsigned)SDL_GetTicks();
    if (now - lastSend_ >= 15 &&
        ((mode_ == Mode::Client && connected_ && hasLocal_) || mode_ == Mode::Host)) {
        lastSend_ = now;
        local_.sendMs = now;
        if (mode_ == Mode::Client) {
            sendTo(p_->server, kState, packState(local_), false);
        } else {
            if (hasLocal_) {
                if (Player* me = findPlayer(players_, 0)) {
                    me->st = local_;
                    me->hasState = true;
                }
            }
            std::string body;
            unsigned cnt = 0;
            for (const Player& q : players_) {
                if (q.hasState) {
                    body += char(q.id);
                    body += packState(q.st);
                    ++cnt;
                }
            }
            if (cnt) {
                body.insert(body.begin(), char(cnt));
                toClients(p_->host, players_, kWorld, body, false);
            }
        }
    }
    enet_host_flush(p_->host);
}

static void toTeam(ENetHost* host, const std::vector<Net::Player>& players, bool ct,
                   const std::string& body) {
    for (const auto& p : players) {
        if (p.id == 0 || p.ct != ct) {
            continue;
        }
        if (ENetPeer* pr = peerOf(host, players, p.id)) {
            sendTo(pr, kChatDown, body, true);
        }
    }
}

void Net::sysLine(const std::string& text) {
    chat_.push_back(text);
    toClients(p_->host, players_, kChatDown, text, true);
}

// Host only: routes one chat line. "/t text" is team chat, "/votekick name", "/yes" and "/no" are votes.
void Net::hostChat(int fromId, const std::string& body) {
    Player* pl = findPlayer(players_, fromId);
    if (!pl || body.empty()) {
        return;
    }
    const bool dead = fromId == 0 ? (hasLocal_ && !(local_.flags & State::kAlive))
                                  : (pl->hasState && !(pl->st.flags & State::kAlive));
    const std::string tag = dead ? "*DEAD* " : "";
    auto reply = [&](const std::string& msg) { // private note to whoever typed the command
        if (fromId == 0) {
            chat_.push_back(msg);
        } else if (ENetPeer* pr = peerOf(p_->host, players_, fromId)) {
            sendTo(pr, kChatDown, msg, true);
        }
    };
    auto lower = [](std::string x) {
        for (char& c : x) {
            c = char(std::tolower((unsigned char)c));
        }
        return x;
    };
    if (body.rfind("/t ", 0) == 0 && body.size() > 3) {
        const std::string line = tag + "(" + (pl->ct ? "Counter-Terrorist" : "Terrorist") + ") " +
                                 pl->name + " : " + body.substr(3);
        if (findPlayer(players_, 0) && findPlayer(players_, 0)->ct == pl->ct) {
            chat_.push_back(line);
        }
        toTeam(p_->host, players_, pl->ct, line);
        return;
    }
    if (body.rfind("/votekick ", 0) == 0) {
        auto& v = p_->vote;
        if (v.target >= 0) {
            reply("A vote is already running.");
            return;
        }
        const std::string want = lower(body.substr(10));
        int target = -1;
        for (const auto& q : players_) {
            if (lower(q.name) == want) {
                target = q.id;
            }
        }
        if (target < 0 || target == 0 || target == fromId) {
            const std::string msg = target == 0 ? "You cannot vote to kick the host."
                                                : "No such player (or that is you).";
            reply(msg);
            return;
        }
        v.target = target;
        v.end = (unsigned)SDL_GetTicks() + 30000u;
        v.yes = {fromId};
        v.no.clear();
        sysLine(pl->name + " called a vote to kick " + findPlayer(players_, target)->name +
                ". Type /yes or /no (30 seconds).");
        voteCheck();
        return;
    }
    if (body == "/yes" || body == "/no") {
        auto& v = p_->vote;
        if (v.target < 0 || fromId == v.target) {
            return;
        }
        (body == "/yes" ? v.yes : v.no).insert(fromId);
        (body == "/yes" ? v.no : v.yes).erase(fromId);
        voteCheck();
        return;
    }
    const std::string line = tag + pl->name + " : " + body;
    chat_.push_back(line);
    toClients(p_->host, players_, kChatDown, line, true);
}

// Strict majority of everyone except the target passes; half or more voting no fails.
void Net::voteCheck() {
    auto& v = p_->vote;
    if (v.target < 0) {
        return;
    }
    Player* t = findPlayer(players_, v.target);
    if (!t) {
        v = Impl::Vote();
        return;
    }
    const int eligible = int(players_.size()) - 1;
    if (int(v.yes.size()) * 2 > eligible) {
        const std::string nm = t->name;
        const int id = t->id;
        v = Impl::Vote();
        sysLine("Vote passed: " + nm + " was kicked.");
        if (ENetPeer* pr = peerOf(p_->host, players_, id)) {
            enet_peer_disconnect(pr, 1);
        }
    } else if (int(v.no.size()) * 2 >= eligible) {
        v = Impl::Vote();
        sysLine("Vote failed.");
    }
}

void Net::voteTick() {
    auto& v = p_->vote;
    if (v.target < 0) {
        return;
    }
    if (!findPlayer(players_, v.target)) {
        v = Impl::Vote();
    } else if ((int)((unsigned)SDL_GetTicks() - v.end) >= 0) {
        v = Impl::Vote();
        sysLine("Vote failed (time ran out).");
    }
}

void Net::sendChat(const std::string& text) {
    if (text.empty() || !p_->host) {
        return;
    }
    const std::string t = clean(text).substr(0, 100);
    if (mode_ == Mode::Host) {
        hostChat(0, t);
    } else if (mode_ == Mode::Client && connected_) {
        sendTo(p_->server, kChatUp, t);
    }
}

void Net::sendVoice(const std::string& data) {
    if (!connected_ || data.empty()) {
        return;
    }
    if (mode_ == Mode::Host) {
        toClients(p_->host, players_, kVoiceDown, char(0) + data, false);
    } else if (mode_ == Mode::Client) {
        sendTo(p_->server, kVoiceUp, data, false);
    }
}

bool Net::popVoice(int& from, std::string& data) {
    if (inVoice_.empty()) {
        return false;
    }
    from = inVoice_.front().first;
    data = inVoice_.front().second;
    inVoice_.erase(inVoice_.begin());
    return true;
}

void Net::sendShot(const Shot& s) {
    if (!connected_) {
        return;
    }
    WShot w;
    w.weapon = s.weapon;
    std::memcpy(w.o, s.o, sizeof w.o);
    std::memcpy(w.f, s.f, sizeof w.f);
    if (mode_ == Mode::Host) {
        toClients(p_->host, players_, kShotDown, pack(w, 0), true);
    } else if (mode_ == Mode::Client) {
        sendTo(p_->server, kShotUp, pack(w));
    }
    enet_host_flush(p_->host);
}

void Net::sendHit(const Hit& h) {
    if (!connected_ || h.other < 0 || h.other > 255) {
        return;
    }
    WHit w;
    w.other = (unsigned char)h.other;
    w.hitgroup = h.hitgroup;
    w.weapon = h.weapon;
    w.dmg = h.dmg;
    if (mode_ == Mode::Host) {
        w.other = 0;
        if (ENetPeer* vp = peerOf(p_->host, players_, h.other)) {
            sendTo(vp, kHitDown, pack(w), true);
        }
    } else if (mode_ == Mode::Client) {
        sendTo(p_->server, kHitUp, pack(w));
    }
    enet_host_flush(p_->host);
}

void Net::sendKill(int killerId, unsigned char weapon, bool headshot) {
    if (!connected_) {
        return;
    }
    WKill w;
    w.killer = (signed char)(killerId < 0 || killerId > 127 ? -1 : killerId);
    w.weapon = weapon;
    w.headshot = headshot ? 1 : 0;
    w.victim = (unsigned char)selfId_;
    if (mode_ == Mode::Host) {
        toClients(p_->host, players_, kKillDown, pack(w), true);
    } else if (mode_ == Mode::Client) {
        sendTo(p_->server, kKillUp, pack(w));
    }
    enet_host_flush(p_->host);
}

void Net::sendRound(const RoundMsg& m, bool reliable) {
    if (mode_ == Mode::Host) {
        toClients(p_->host, players_, kRound, pack(m), reliable);
    }
}

void Net::sendCfg(const CfgMsg& m) {
    if (mode_ != Mode::Host) {
        return;
    }
    cfgBlob_ = pack(m);
    toClients(p_->host, players_, kCfg, cfgBlob_, true);
}

void Net::sendDrop(const DropMsg& m) {
    if (!connected_) {
        return;
    }
    if (mode_ == Mode::Host) {
        toClients(p_->host, players_, kDropDown, pack(m), true);
    } else if (mode_ == Mode::Client) {
        sendTo(p_->server, kDropUp, pack(m));
    }
}

void Net::sendNade(const NadeMsg& m) {
    if (!connected_) {
        return;
    }
    WNade w{};
    w.kind = m.kind;
    w.weapon = m.weapon;
    w.drop = m.drop;
    w.uid = m.uid;
    w.age = m.age;
    w.delayMs = 0;
    std::memcpy(w.pos, m.pos, sizeof w.pos);
    std::memcpy(w.fwd, m.fwd, sizeof w.fwd);
    if (mode_ == Mode::Host) {
        toClients(p_->host, players_, kNadeDown, pack(w, 0), true);
    } else if (mode_ == Mode::Client) {
        sendTo(p_->server, kNadeUp, pack(w));
    }
    enet_host_flush(p_->host);
}

bool Net::popNade(int& from, NadeMsg& m, float& delaySec) {
    if (inNades_.empty()) {
        return false;
    }
    from = inNades_.front().from;
    m = inNades_.front().m;
    delaySec = inNades_.front().delay;
    inNades_.erase(inNades_.begin());
    return true;
}

bool Net::popRound(RoundMsg& m) {
    if (inRound_.empty()) {
        return false;
    }
    m = inRound_.front();
    inRound_.erase(inRound_.begin());
    return true;
}

bool Net::popCfg(CfgMsg& m) {
    if (inCfg_.empty()) {
        return false;
    }
    m = inCfg_.front();
    inCfg_.erase(inCfg_.begin());
    return true;
}

bool Net::popDrop(DropMsg& m) {
    if (inDrops_.empty()) {
        return false;
    }
    m = inDrops_.front();
    inDrops_.erase(inDrops_.begin());
    return true;
}

bool Net::popShot(int& from, Shot& s) {
    if (inShots_.empty()) {
        return false;
    }
    from = inShots_.front().from;
    s = inShots_.front().s;
    inShots_.erase(inShots_.begin());
    return true;
}

bool Net::popHit(Hit& h) {
    if (inHits_.empty()) {
        return false;
    }
    h = inHits_.front();
    inHits_.erase(inHits_.begin());
    return true;
}

bool Net::popKill(Kill& k) {
    if (inKills_.empty()) {
        return false;
    }
    k = inKills_.front();
    inKills_.erase(inKills_.begin());
    return true;
}

bool Net::popChat(std::string& line) {
    if (chat_.empty()) {
        return false;
    }
    line = chat_.front();
    chat_.erase(chat_.begin());
    return true;
}

std::string Net::routerIp() const {
    if (mode_ == Mode::Host) {
        return localIp();
    }
    if (mode_ == Mode::Client && connected_ && p_->server) {
        char buf[64] = {0};
        if (enet_address_get_host_ip(&p_->server->address, buf, sizeof buf) == 0) {
            return buf;
        }
    }
    return std::string();
}

int Net::pingMs() const {
    if (!connected_ || !p_->host) {
        return -1;
    }
    if (mode_ == Mode::Client) {
        return p_->server && p_->server->state == ENET_PEER_STATE_CONNECTED
                   ? int(p_->server->roundTripTime)
                   : -1;
    }
    int worst = -1;
    for (size_t i = 0; i < p_->host->peerCount; ++i) {
        const ENetPeer* pr = &p_->host->peers[i];
        if (pr->state == ENET_PEER_STATE_CONNECTED) {
            worst = std::max(worst, int(pr->roundTripTime));
        }
    }
    return worst;
}

std::string Net::pauseInfo() const {
    if (!connected_) {
        return std::string();
    }
    const std::string ip = routerIp();
    const int ms = pingMs();
    std::string s =
        "Router IP " + (ip.empty() ? std::string("?") : ip + ":" + std::to_string(kGamePort));
    if (mode_ == Mode::Client) {
        s += ms >= 0 ? "  Ping " + std::to_string(ms) + " ms" : "  Ping -";
    } else {
        s += ms >= 0 ? "  Ping " + std::to_string(ms) + " ms (worst)" : "  Ping -";
    }
    return s;
}

std::string Net::status() const {
    auto names = [&] {
        std::string s;
        for (size_t i = 0; i < players_.size(); ++i) {
            if (i) {
                s += ", ";
            }
            s += players_[i].name;
            if (!players_[i].ready) {
                s += " (lobby)";
            }
        }
        return s;
    };
    if (mode_ == Mode::Host) {
        const std::string ip = localIp();
        return "Hosting" +
               (ip.empty() ? std::string() : " " + ip + ":" + std::to_string(kGamePort)) + " - " +
               std::to_string(players_.size()) + "/" + std::to_string(kMaxPlayers) + ": " + names();
    }
    if (mode_ == Mode::Client) {
        return connected_
                   ? "Connected - " + std::to_string(players_.size()) + " players: " + names()
                   : "Connecting...";
    }
    if (scanning_) {
        return "Searching the network...";
    }
    if (!found_.empty()) {
        const Server& s = found_[0];
        return "Found " + std::to_string(found_.size()) + ": " + s.name + " (" + s.ip + ") " +
               s.map + " " + std::to_string(s.players) + "/" + std::to_string(s.max);
    }
    return error_;
}
