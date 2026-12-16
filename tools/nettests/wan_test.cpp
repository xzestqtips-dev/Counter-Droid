// Connects a host and a client through tools/nettests/wanproxy.py and reports what a player would feel.
// usage: wan_test [seconds=12] [proxyPort=41000]
#include "net/net.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
using clk = std::chrono::steady_clock;
static double nowS() { return std::chrono::duration<double>(clk::now().time_since_epoch()).count(); }
struct Stat {
    std::vector<double> gaps; double last = 0; unsigned seq = 0;
    void seen(unsigned s) { if (s != seq) { seq = s; double t = nowS(); if (last > 0) gaps.push_back((t - last) * 1000); last = t; } }
    void report(const char* n) {
        if (gaps.empty()) { printf("%-22s no updates!\n", n); return; }
        std::sort(gaps.begin(), gaps.end()); double sum = 0; for (double g : gaps) sum += g;
        printf("%-22s %5zu updates  avg gap %5.1f ms  p95 %6.1f ms  worst %6.1f ms\n", n, gaps.size(),
               sum / gaps.size(), gaps[size_t(gaps.size() * 0.95)], gaps.back());
    }
};
int main(int argc, char** argv) {
    const int secs = argc > 1 ? atoi(argv[1]) : 12, port = argc > 2 ? atoi(argv[2]) : 41000;
    Net h, c; std::string e;
    if (!h.host("Host", "de_dust2", e)) { printf("host: %s\n", e.c_str()); return 2; }
    c.connect("127.0.0.1", port, "Client", e);
    for (int i = 0; i < 600 && !c.connected(); ++i) { h.update(); c.update(); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
    if (!c.connected()) { printf("client never connected\n"); return 1; }
    h.setReady(true); c.setReady(true);
    Net::State hs, cs; hs.flags = cs.flags = Net::State::kAlive | Net::State::kGround;
    strcpy(hs.weapon, "ak47"); strcpy(cs.weapon, "m4a1");
    Stat atClient, atHost; std::vector<double> killLat; double sentKill = 0, nextKill = nowS() + 1; int sentK = 0;
    const double end = nowS() + secs; double t0 = nowS();
    while (nowS() < end) {
        double t = nowS() - t0; hs.o[0] = 100 * (float)t; cs.o[1] = 80 * (float)t; hs.yaw = fmodf(90 * (float)t, 360); cs.yaw = fmodf(120 * (float)t, 360);
        h.setLocalState(hs); c.setLocalState(cs); h.update(); c.update();
        for (auto& p : c.players()) if (p.id == 0) atClient.seen(p.stSeq);
        for (auto& p : h.players()) if (p.id != 0) atHost.seen(p.stSeq);
        if (nowS() >= nextKill) { h.sendKill(0, 1, false); sentKill = nowS(); ++sentK; nextKill += 1; }
        Net::Kill k; while (c.popKill(k)) killLat.push_back((nowS() - sentKill) * 1000);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    atClient.report("client sees host"); atHost.report("host sees client");
    if (!killLat.empty()) { std::sort(killLat.begin(), killLat.end()); printf("%-22s %d sent, %d received (%s)  median %.0f ms  worst %.0f ms\n", "kill/hit events", sentK, (int)killLat.size(), (int)killLat.size() > sentK ? "DUPLICATES!" : (int)killLat.size() == sentK ? "exact" : "missing", killLat[killLat.size() / 2], killLat.back()); }
    else printf("reliable kill event    0/%d delivered\n", sentK);
    printf("ping shown to player: %d ms\n", c.pingMs());
    return 0;
}
